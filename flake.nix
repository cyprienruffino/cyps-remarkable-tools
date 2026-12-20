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
        "rm-setup-claude"
        "rm-setup-debian"
      ];
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
    in
    {
      packages = forAllSystems (pkgs: let tools = self.packages.${pkgs.stdenv.hostPlatform.system}; in rec {
        # Every tool that runs on the PC, in one package
        default = remarkable-tools;
        remarkable-tools = pkgs.symlinkJoin {
          name = "remarkable-tools";
          paths = map (name: tools.${name}) toolNames;
          meta.description = "Tools, on a PC, for developing apps for the reMarkable Paper Pro family";
        };

        # The device side of rm-input, static so it doesn't depend on the tablet's libraries
        rm-input-device = pkgs.pkgsCross.aarch64-multiplatform.stdenv.mkDerivation {
          pname = "rm-input-device";
          version = "0.1.0";
          src = "${xochitl-helpers}/rm-input";
          buildInputs = [ pkgs.pkgsCross.aarch64-multiplatform.glibc.static ];
          buildPhase = "$CC -O2 -static -Wall -o rm-input rm-input.c";
          installPhase = "install -Dm755 rm-input $out/bin/rm-input";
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
        appload-run = pkgs.stdenv.mkDerivation {
          pname = "appload-run";
          version = "0.1.0";
          src = ./appload-run;
          nativeBuildInputs = [ pkgs.cmake pkgs.ninja pkgs.qt6.wrapQtAppsHook ];
          buildInputs = [ pkgs.qt6.qtbase pkgs.qt6.qtdeclarative ];
          meta.mainProgram = "appload-run";
        };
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
        # Claude Code on the tablet, with tablet/AGENTS.md
        rm-setup-claude = pkgs.writeShellApplication {
          name = "rm-setup-claude";
          runtimeInputs = [ pkgs.openssh pkgs.curl pkgs.jq pkgs.coreutils ];
          text = builtins.replaceStrings [ "@agentsMd@" ] [ "${./tablet/AGENTS.md}" ]
            (builtins.readFile ./scripts/rm-setup-claude.sh);
          # The remote scripts are quoted for the tablet's shell on purpose
          excludeShellChecks = [ "SC2016" "SC2029" "SC2088" ];
        };
        # A Debian chroot on the tablet, to build programs there
        rm-setup-debian = pkgs.writeShellApplication {
          name = "rm-setup-debian";
          runtimeInputs = [ pkgs.openssh pkgs.go-containerregistry ];
          text = builtins.replaceStrings
            [ "@debianLauncher@" "@gitWrapper@" ]
            [ "${./tablet/debian}" "${./tablet/git}" ]
            (builtins.readFile ./scripts/rm-setup-debian.sh);
          excludeShellChecks = [ "SC2016" "SC2029" "SC2088" ];
        };
        rm-logs = pkgs.writeShellApplication {
          name = "rm-logs";
          runtimeInputs = [ pkgs.openssh ];
          text = builtins.readFile ./scripts/rm-logs.sh;
          excludeShellChecks = [ "SC2029" ];
        };
      });

      # remarkable-tools and each tool, in pkgs
      overlays.default = final: _: {
        remarkable-tools = self.packages.${final.stdenv.hostPlatform.system}.remarkable-tools;
      } // nixpkgs.lib.genAttrs toolNames (name: self.packages.${final.stdenv.hostPlatform.system}.${name});

      # For a NixOS configuration: programs.remarkable-tools.enable = true;
      nixosModules.default = { config, lib, pkgs, ... }: {
        options.programs.remarkable-tools = {
          enable = lib.mkEnableOption "the tools for developing reMarkable apps";
          package = lib.mkOption {
            type = lib.types.package;
            default = self.packages.${pkgs.stdenv.hostPlatform.system}.remarkable-tools;
            defaultText = lib.literalMD "this flake's remarkable-tools";
            description = "The tools, as one package";
          };
        };
        config = lib.mkIf config.programs.remarkable-tools.enable {
          environment.systemPackages = [ config.programs.remarkable-tools.package ];
        };
      };

      templates.appload = {
        path = ./templates/appload;
        description = "AppLoad application with a QML frontend and a C++ backend";
      };
      templates.default = self.templates.appload;

      devShells = forAllSystems (pkgs:
        let
          cross = pkgs.pkgsCross.aarch64-multiplatform;
        in
        {
          default = pkgs.mkShell {
            packages = [
              cross.buildPackages.gcc
              pkgs.cmake
              pkgs.ninja
              pkgs.pkg-config
              pkgs.python3
              # rcc, qml and qmltestrunner, for AppLoad frontends
              pkgs.qt6.qtbase
              pkgs.qt6.qtdeclarative
              self.packages.${pkgs.stdenv.hostPlatform.system}.remarkable-tools
            ];

            RM_TOOLCHAIN_FILE = "${self}/cmake/aarch64-remarkable.cmake";
            # Don't embed Nix store library paths in device binaries
            NIX_DONT_SET_RPATH_aarch64_unknown_linux_gnu = 1;
            NIX_NO_SELF_RPATH = 1;
            RCC_EXECUTABLE = "${pkgs.qt6.qtbase}/libexec/rcc";
            QT_PLUGIN_PATH = "${pkgs.qt6.qtbase}/${pkgs.qt6.qtbase.qtPluginPrefix}";
            QML2_IMPORT_PATH = "${pkgs.qt6.qtdeclarative}/${pkgs.qt6.qtbase.qtQmlPrefix}";

            # rcc lives in libexec
            shellHook = ''
              export PATH="$PATH:${pkgs.qt6.qtbase}/libexec"
            '';
          };
        });
    };
}
