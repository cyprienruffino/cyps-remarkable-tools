# Installs Claude Code on the tablet, and tells it about the tablet.
#   rm-setup-claude [VERSION]
# Downloads Anthropic's linux-arm64 build (the latest, or VERSION), checks it
# against the release's manifest, and copies it to ~/.local/bin/claude: the
# stock binary runs as it is on the Paper Pro family's glibc. Also installs
# AGENTS.md (what the tablet is, where to work, how to build programs) as
# ~/.claude/AGENTS.md, imported by ~/.claude/CLAUDE.md.
# Then log in over ssh, where copy-paste works: run claude, then /login.
# RM_HOST picks the ssh host (default: remarkable).

host="${RM_HOST:-remarkable}"
base=https://downloads.claude.ai/claude-code-releases
agents="@agentsMd@"

version="${1:-$(curl -fsSL "$base/latest")}"
if ! [[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "Unexpected version from $base/latest: $version" >&2
    exit 1
fi

manifest="$(curl -fsSL "$base/$version/manifest.json")"
checksum="$(jq -r '.platforms["linux-arm64"].checksum // empty' <<<"$manifest")"
if [ -z "$checksum" ]; then
    echo "No linux-arm64 build in Claude Code $version's manifest" >&2
    exit 1
fi

installed="$(ssh "$host" '~/.local/bin/claude --version 2>/dev/null' || true)"
if [ "${installed%% *}" = "$version" ]; then
    echo "Claude Code $version is already on $host"
else
    # Kept between runs: it's a few hundred MB
    cache="${XDG_CACHE_HOME:-$HOME/.cache}/rm-setup-claude"
    binary="$cache/claude-$version-linux-arm64"
    mkdir -p "$cache"
    if ! echo "$checksum  $binary" | sha256sum -c --status 2>/dev/null; then
        echo "Downloading Claude Code $version (linux-arm64)"
        curl -fL --progress-bar "$base/$version/linux-arm64/claude" -o "$binary.part"
        if ! echo "$checksum  $binary.part" | sha256sum -c --status; then
            rm -f "$binary.part"
            echo "Checksum mismatch for the download" >&2
            exit 1
        fi
        mv "$binary.part" "$binary"
    fi

    echo "Copying Claude Code $version to $host"
    ssh "$host" 'mkdir -p ~/.local/bin'
    scp -q "$binary" "$host:.local/bin/claude.new"
    ssh "$host" 'chmod +x ~/.local/bin/claude.new && mv ~/.local/bin/claude.new ~/.local/bin/claude'
fi

# AGENTS.md, imported by CLAUDE.md (Claude Code reads CLAUDE.md files); a
# CLAUDE.md of the user's own keeps its content.
ssh "$host" 'mkdir -p ~/.claude'
scp -q "$agents" "$host:.claude/AGENTS.md"
ssh "$host" 'set -e
    grep -qx "@AGENTS.md" ~/.claude/CLAUDE.md 2>/dev/null || echo "@AGENTS.md" >> ~/.claude/CLAUDE.md
    # The PATH of login shells, for claude and debian
    grep -q "\.local/bin" ~/.profile 2>/dev/null || echo "export PATH=\$PATH:/home/root/.local/bin" >> ~/.profile
    ~/.local/bin/claude --version'

echo "Done. Log in from a shell on $host: run claude, then /login"
