{
  description = "Parrot Solitaire";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      each = f: nixpkgs.lib.genAttrs systems (system:
        f (import nixpkgs { inherit system; }));
    in {
      packages = each (pkgs: {
        default = pkgs.stdenv.mkDerivation {
          pname = "parrot-solitaire";
          version = pkgs.lib.removeSuffix "\n" (builtins.readFile ./VERSION);
          src = ./.;
          nativeBuildInputs = [ pkgs.gnumake pkgs.pkg-config ];
          buildInputs = [ pkgs.raylib pkgs.liberation_ttf ];
          buildPhase = ''
            make test
            make game FONT_PATH=${pkgs.liberation_ttf}/share/fonts/truetype/LiberationSans-Bold.ttf
          '';
          installPhase = ''
            mkdir -p $out/bin
            cp build/parrot-solitaire $out/bin/parrot-solitaire
          '';
          meta = {
            description = "Spider Solitaire, without the junk.";
            mainProgram = "parrot-solitaire";
            platforms = pkgs.lib.platforms.linux;
          };
        };
      });

      checks = each (pkgs: {
        rules = self.packages.${pkgs.stdenv.hostPlatform.system}.default;
      });

      devShells = each (pkgs: {
        default = pkgs.mkShell {
          packages = [
            pkgs.gnumake
            pkgs.gdb
            pkgs.pkg-config
            pkgs.raylib
            pkgs.liberation_ttf
          ];
          shellHook = ''
            export FONT_PATH=${pkgs.liberation_ttf}/share/fonts/truetype/LiberationSans-Bold.ttf
          '';
        };
      });
    };
}
