# appload-run: runs AppLoad QML apps in a window or off-screen, with Qt
{ stdenv, cmake, ninja, qt6, ... }:

stdenv.mkDerivation {
  pname = "appload-run";
  version = "0.1.0";
  src = ./.;
  nativeBuildInputs = [ cmake ninja qt6.wrapQtAppsHook ];
  buildInputs = [ qt6.qtbase qt6.qtdeclarative ];
  meta.mainProgram = "appload-run";
}
