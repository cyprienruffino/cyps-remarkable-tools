{
  description = "Tools for developing reMarkable apps (AppLoad, xovi) on the Paper Pro family";

  # Binaries link against this nixpkgs' glibc, which must not be newer than the
  # device's: 25.11 has glibc 2.40, reMarkable OS 3.29 has 2.43.
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-25.11";
  # What runs on the tablet (rm-input's device program among it)
  inputs.xochitl-helpers = { url = "github:cyprienruffino/xochitl-helpers"; flake = false; };

  outputs = { self, nixpkgs, xochitl-helpers }:
    let
      # The tools that run on the PC
      toolNames = [
        "appload-run"
        "rm-deploy"
        "rm-deploy-extension"
        "rm-logs"
        "rm-screenshot"
        "rm-input"
      ];
      # Linux and macOS
      systems = [ "x86_64-linux" "aarch64-linux" "x86_64-darwin" "aarch64-darwin" ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
    in
    {
      packages = forAllSystems (pkgs: let tools = self.packages.${pkgs.stdenv.hostPlatform.system}; in rec {
        # Every tool that runs on the PC, in one package
        default = remarkable-appload-devtools;
        remarkable-appload-devtools = pkgs.symlinkJoin {
          name = "remarkable-appload-devtools";
          paths = map (name: tools.${name}) toolNames;
          meta.description = "Tools, on a PC, for developing apps for the reMarkable Paper Pro family";
        };

        # The device side of rm-input, static so it doesn't depend on the
        # tablet's libraries. Zig cross-compiles it from any system, macOS
        # included, with its own musl.
        rm-input-device = pkgs.stdenvNoCC.mkDerivation {
          pname = "rm-input-device";
          version = "0.1.0";
          src = "${xochitl-helpers}/rm-input";
          nativeBuildInputs = [ pkgs.zig ];
          buildPhase = ''
            export ZIG_GLOBAL_CACHE_DIR=$TMPDIR/zig-cache ZIG_LOCAL_CACHE_DIR=$TMPDIR/zig-cache
            zig cc -target aarch64-linux-musl -static -O2 -s -Wall -o rm-input rm-input.c
          '';
          installPhase = "install -Dm755 rm-input $out/bin/rm-input";
          dontStrip = true;
        };
        rm-deploy-extension = pkgs.writeShellApplication {
          name = "rm-deploy-extension";
          runtimeInputs = [ pkgs.openssh pkgs.coreutils ];
          text = builtins.readFile ./scripts/rm-deploy-extension.sh;
          # The remote scripts are quoted for the tablet's shell on purpose
          excludeShellChecks = [ "SC2016" "SC2029" ];
        };
        rm-input = pkgs.writeShellApplication {
          name = "rm-input";
          runtimeInputs = [ pkgs.openssh pkgs.coreutils ];
          text = builtins.replaceStrings [ "@rmInputDevice@" ] [ "${rm-input-device}" ] (builtins.readFile ./scripts/rm-input.sh);
          excludeShellChecks = [ "SC2029" ];
        };
        appload-run = pkgs.callPackage ./appload-run/package.nix { };
        rm-deploy = pkgs.writeShellApplication {
          name = "rm-deploy";
          runtimeInputs = [ pkgs.openssh pkgs.gnutar ];
          text = builtins.readFile ./scripts/rm-deploy.sh;
          # Paths in the ssh commands are expanded locally on purpose
          excludeShellChecks = [ "SC2029" ];
        };
        rm-screenshot = pkgs.writeShellApplication {
          name = "rm-screenshot";
          runtimeInputs = [ pkgs.openssh ];
          text = builtins.readFile ./scripts/rm-screenshot.sh;
          # The remote script is quoted for the tablet's shell on purpose
          excludeShellChecks = [ "SC2016" "SC2029" ];
        };
        rm-logs = pkgs.writeShellApplication {
          name = "rm-logs";
          runtimeInputs = [ pkgs.openssh ];
          text = builtins.readFile ./scripts/rm-logs.sh;
          excludeShellChecks = [ "SC2029" ];
        };
      });

      # For reNix (remarkable.packages entries): appload-run on the tablet,
      # which reNix's CI caches. In a tablet's home-manager configuration:
      #   remarkable.packages = remarkable-appload-devtools.renixPackages;
      #   home.packages = [ config.remarkable.packages.appload-run.package ];
      renixPackages.appload-run.recipe = ./tablet/package.nix;

      # remarkable-appload-devtools and each tool, in pkgs
      overlays.default = final: _: {
        remarkable-appload-devtools = self.packages.${final.stdenv.hostPlatform.system}.remarkable-appload-devtools;
      } // nixpkgs.lib.genAttrs toolNames (name: self.packages.${final.stdenv.hostPlatform.system}.${name});

      # For a NixOS, nix-darwin or home-manager configuration:
      #   programs.remarkable-appload-devtools.enable = true;
      nixosModules.default = self.lib.module (cfg: { environment.systemPackages = [ cfg.package ]; });
      darwinModules.default = self.nixosModules.default;
      homeModules.default = self.lib.module (cfg: { home.packages = [ cfg.package ]; });

      lib.module = install: { config, lib, pkgs, ... }:
        let cfg = config.programs.remarkable-appload-devtools; in {
          options.programs.remarkable-appload-devtools = {
            enable = lib.mkEnableOption "the tools for developing reMarkable apps";
            package = lib.mkOption {
              type = lib.types.package;
              default = self.packages.${pkgs.stdenv.hostPlatform.system}.remarkable-appload-devtools;
              defaultText = lib.literalMD "this flake's remarkable-appload-devtools";
              description = "The tools, as one package";
            };
          };
          config = lib.mkIf cfg.enable (install cfg);
        };

      templates.appload = {
        path = ./templates/appload;
        description = "AppLoad application with a QML frontend and a C++ backend";
      };
      templates.default = self.templates.appload;

      devShells = forAllSystems (pkgs:
        let
          # The cross compiler: nixpkgs' GCC on Linux; on macOS, where it
          # doesn't build, clang with the same glibc and libstdc++
          linux = pkgs.stdenv.hostPlatform.isLinux;
          gcc = pkgs.pkgsCross.aarch64-multiplatform.buildPackages.gcc;
          clang = import ./cmake/clang-toolchain.nix {
            inherit pkgs;
            target = nixpkgs.legacyPackages.aarch64-linux;
          };
        in
        {
          default = pkgs.mkShell ({
            packages = [
              (if linux then gcc else clang)
              pkgs.cmake
              pkgs.ninja
              pkgs.pkg-config
              pkgs.python3
              # rcc, qml and qmltestrunner, for AppLoad frontends
              pkgs.qt6.qtbase
              pkgs.qt6.qtdeclarative
              self.packages.${pkgs.stdenv.hostPlatform.system}.remarkable-appload-devtools
            ];

            RM_TOOLCHAIN_FILE = "${self}/cmake/aarch64-remarkable.cmake";
            RCC_EXECUTABLE = "${pkgs.qt6.qtbase}/libexec/rcc";
            QT_PLUGIN_PATH = "${pkgs.qt6.qtbase}/${pkgs.qt6.qtbase.qtPluginPrefix}";
            QML2_IMPORT_PATH = "${pkgs.qt6.qtdeclarative}/${pkgs.qt6.qtbase.qtQmlPrefix}";

            # rcc lives in libexec
            shellHook = ''
              export PATH="$PATH:${pkgs.qt6.qtbase}/libexec"
            '';
          } // (if linux then {
            # Don't embed Nix store library paths in device binaries
            NIX_DONT_SET_RPATH_aarch64_unknown_linux_gnu = 1;
            NIX_NO_SELF_RPATH = 1;
          } else {
            RM_CC = "aarch64-remarkable-linux-gnu-clang";
            RM_CXX = "aarch64-remarkable-linux-gnu-clang++";
          }));
        });
    };
}
