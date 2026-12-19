# Sets up a Debian chroot on the tablet, to build programs on the tablet
# itself, the `debian` command that enters it, and git and OpenSSH from it.
#   rm-setup-debian [PACKAGE...]
# Unpacks Debian's official arm64 image (DEBIAN_IMAGE, default
# docker.io/library/debian:trixie) into /home/debian, unless it's there
# already, then installs PACKAGEs with apt (by default a C/C++ toolchain:
# build-essential, cmake, ninja-build, pkg-config, git, openssh-client, gdb).
# Programs built in it run on the tablet itself, as long as Debian's glibc is
# no newer than the tablet's: trixie has 2.41, reMarkable OS 3.29 has 2.43.
# Also makes Debian's git, and its ssh, scp, sftp, ssh-keygen and ssh-keyscan
# when openssh-client is installed, commands of the tablet's own shell.
# Everything is in /home/debian and ~/.local/bin, but for the ssh and scp
# aliases in ~/.bashrc: removing them (after a reboot, which drops the
# chroot's mounts) removes it all.
# RM_HOST picks the ssh host (default: remarkable).

host="${RM_HOST:-remarkable}"
image="${DEBIAN_IMAGE:-docker.io/library/debian:trixie}"
launcher="@debianLauncher@"
wrapper="@gitWrapper@"
packages=("$@")
if [ ${#packages[@]} -eq 0 ]; then
    packages=(build-essential cmake ninja-build pkg-config git openssh-client ca-certificates gdb file)
fi

ssh "$host" 'mkdir -p ~/.local/bin'
scp -q "$launcher" "$host:.local/bin/debian"
ssh "$host" 'chmod +x ~/.local/bin/debian'

if ssh "$host" 'test -x /home/debian/usr/bin/apt-get'; then
    echo "/home/debian is there already"
else
    echo "Unpacking $image (arm64) into $host:/home/debian"
    ssh "$host" 'rm -rf /home/debian.new && mkdir /home/debian.new'
    crane export --platform linux/arm64 "$image" - |
        ssh "$host" 'tar xpf - -C /home/debian.new && mv /home/debian.new /home/debian'
fi

# Debian's glibc must not be newer than the tablet's, for the programs built
# there to run on the tablet
ssh "$host" 'set -e
    tablet=$(/lib/libc.so.6 | sed -n "1s/.* version \([0-9.]*\)\.$/\1/p")
    debian=$(~/.local/bin/debian /lib/aarch64-linux-gnu/libc.so.6 | sed -n "1s/.* version \([0-9.]*\)\.$/\1/p")
    echo "glibc: tablet $tablet, Debian $debian"
    if [ "$(printf "%s\n%s\n" "$debian" "$tablet" | sort -t. -k1,1n -k2,2n | tail -n 1)" != "$tablet" ]; then
        echo "Warning: the glibc in Debian is newer than the tablet one, programs built there will not run outside it" >&2
    fi'

echo "Installing ${packages[*]}"
ssh "$host" "~/.local/bin/debian sh -c 'export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq && apt-get install -y -qq --no-install-recommends ${packages[*]} && apt-get clean'"

# Debian's git and OpenSSH in the tablet's shell: one wrapper, which runs the
# command it's called as
scp -q "$wrapper" "$host:.local/bin/debian-git.new"
ssh "$host" 'set -e
    cd ~/.local/bin
    chmod 755 debian-git.new
    mv debian-git.new git
    for c in ssh scp sftp ssh-keygen ssh-keyscan; do
        if [ -x "/home/debian/usr/bin/$c" ]; then ln -sf git "$c"; fi
    done
    # OpenSSH takes the home directory from /etc/passwd: /root in Debian
    mkdir -p -m 700 ~/.ssh
    for f in .ssh .gitconfig; do
        if [ -e "/home/debian/root/$f" ] && [ ! -L "/home/debian/root/$f" ]; then
            echo "Warning: /home/debian/root/$f is not a link to ~/$f, left as it is" >&2
        else
            ln -sfn "/home/root/$f" "/home/debian/root/$f"
        fi
    done
    # Dropbear has its own ssh and scp, first on the PATH
    for c in ssh scp; do
        if [ -x "/home/debian/usr/bin/$c" ] && ! grep -q "^alias $c=" ~/.bashrc 2>/dev/null; then
            echo "alias $c=/home/root/.local/bin/$c" >> ~/.bashrc
        fi
    done'

ssh "$host" 'du -sh /home/debian; ~/.local/bin/debian sh -c "gcc --version 2>/dev/null | head -n 1"'
echo "Done: run debian on $host for a shell, or debian CMD to run one command"
