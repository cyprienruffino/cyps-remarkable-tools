# A cross compiler for the tablets that runs on any system, macOS included:
# clang and lld, with a sysroot of nixpkgs' own aarch64-linux glibc (with the kernel
# headers) and GCC runtime (libstdc++, libgcc), which come from the binary
# cache rather than being built. Binaries link against the same glibc and
# libstdc++ as with the GCC cross compiler of the Linux dev shell.
#
# Gives aarch64-remarkable-linux-gnu-clang and -clang++.
#
#   pkgs: the host's packages; target: nixpkgs' aarch64-linux packages
{ pkgs, target }:

let
  gcc = target.stdenv.cc.cc;
  triple = "aarch64-unknown-linux-gnu";
  inherit (gcc) version;
  llvm = pkgs.llvmPackages;

  # The usual layout: usr/include, usr/lib, and GCC's own files under
  # usr/lib/gcc, where clang looks for them
  sysroot = pkgs.runCommand "remarkable-sysroot" { } ''
    mkdir -p $out/usr/include $out/usr/lib/gcc/${triple}
    cp -rs --no-preserve=mode ${target.glibc.dev}/include/. $out/usr/include/
    mkdir -p $out/usr/include/c++
    ln -s ${gcc}/include/c++/${version} $out/usr/include/c++/${version}
    cp -rs --no-preserve=mode ${target.glibc}/lib/. $out/usr/lib/
    # glibc's linker scripts (libc.so...) name its libraries by their store
    # paths, which a linker looks for inside the sysroot: by its own instead
    for f in $out/usr/lib/*.so; do
      if [ -L "$f" ] && grep -q GROUP "$f"; then
        sed 's|${target.glibc}/lib/|/usr/lib/|g' "$(readlink "$f")" > "$f.script"
        mv "$f.script" "$f"
      fi
    done
    ln -s ${gcc}/lib/gcc/${triple}/${version} $out/usr/lib/gcc/${triple}/${version}
    for a in libstdc++.a libstdc++fs.a libstdc++exp.a libsupc++.a libatomic.a; do
      ln -s ${gcc}/lib/$a $out/usr/lib/$a
    done
    ln -s ${target.stdenv.cc.cc.lib}/lib/libgcc_s.so.1 $out/usr/lib/libgcc_s.so.1
  '';

  flags = [
    "--target=${triple}"
    "--sysroot=${sysroot}"
    "-resource-dir=${llvm.clang}/resource-root"
    "--ld-path=${llvm.lld}/bin/ld.lld"
    # (the link flags, on commands that only compile)
    "-Wno-unused-command-line-argument"
    "--rtlib=libgcc"
    "--unwindlib=libgcc"
  ];
  wrapper = name: mode: pkgs.writeShellScriptBin name ''
    exec ${llvm.clang-unwrapped}/bin/clang ${mode} ${toString flags} "$@"
  '';
in
pkgs.symlinkJoin {
  name = "remarkable-clang-toolchain";
  paths = [
    (wrapper "aarch64-remarkable-linux-gnu-clang" "")
    (wrapper "aarch64-remarkable-linux-gnu-clang++" "--driver-mode=g++ -stdlib=libstdc++")
    llvm.lld
  ];
  passthru = { inherit sysroot; };
}
