{
  description = "Adaptive accessibility cursor effect for KDE Plasma 6 Wayland";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      supportedSystems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = nixpkgs.lib.genAttrs supportedSystems;
    in
    {
      packages = forAllSystems (system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          kde = pkgs.kdePackages;
        in
        {
          default = self.packages.${system}.kwin-effect-adaptivecursor;
          kwin-effect-adaptivecursor = pkgs.stdenv.mkDerivation {
            pname = "kwin-effect-adaptivecursor";
            version = "0.2.7";
            src = self;

            nativeBuildInputs = [
              pkgs.cmake
              pkgs.ninja
              pkgs.pkg-config
              kde.extra-cmake-modules
              kde.wrapQtAppsHook
            ];

            buildInputs = [
              kde.qtbase
              kde.qtdeclarative
              kde.kconfig
              kde.kconfigwidgets
              kde.kcoreaddons
              kde.ki18n
              kde.kcmutils
              kde.kwindowsystem
              kde.kwin
              pkgs.libdrm
              pkgs.libepoxy
              pkgs.vulkan-headers
              pkgs.wayland
              pkgs.wayland-protocols
            ];

            cmakeFlags = [
              "-DCMAKE_BUILD_TYPE=RelWithDebInfo"
              "-DADAPTIVECURSOR_ALLOW_UNVERIFIED_KWIN=ON"
              "-DBUILD_TESTING=OFF"
            ];

            meta = with pkgs.lib; {
              description = "Windows-style inverted cursor with adaptive outlines for KDE Plasma Wayland";
              homepage = "https://github.com/Lomuss33/kwin-effect-adaptivecursor";
              license = licenses.gpl2Plus;
              platforms = platforms.linux;
              mainProgram = "adaptivecursor-settings";
            };
          };
        });
    };
}
