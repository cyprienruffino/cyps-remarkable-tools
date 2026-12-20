# appload-run on the tablet: tablet/appload-run, the wrapper that runs apps
# off-screen, calling the appload-run program. For reNix, which caches it
# (renixPackages in flake.nix).
{ callPackage, runCommand, ... }:

let
  program = callPackage ../appload-run/package.nix { };
in
runCommand "appload-run-tablet-${program.version}" { meta.mainProgram = "appload-run"; } ''
  install -Dm755 ${./appload-run} $out/bin/appload-run
  substituteInPlace $out/bin/appload-run --replace-fail @program@ ${program}/bin/appload-run
''
