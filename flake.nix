{
  description = "wert dwm: dockapps, dockmenu python env and dwm dev shell";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    dockapps-src = {
      url = "git+https://repo.or.cz/dockapps.git";
      flake = false;
    };
  };

  outputs = { self, nixpkgs, dockapps-src }:
    let
      system = "x86_64-linux";
      pkgs = import nixpkgs { inherit system; };
      inherit (pkgs) lib stdenv;

      version = "unstable-${dockapps-src.lastModifiedDate or "unknown"}";
      xlibs = with pkgs; [ libx11 libxext libxpm ];

      # Copy one app's subdirectory out of the dockapps monorepo
      unpackSub = dir: ''
        cp -r ${dockapps-src}/${dir}/. .
        chmod -R u+w .
      '';

      libdockapp = stdenv.mkDerivation {
        pname = "libdockapp";
        inherit version;
        src = dockapps-src;
        unpackPhase = unpackSub "libdockapp" + ''
          rm -rf examples
          mkdir -p examples
          echo "EXTRA_DIST =" > examples/Makefile.am
        '';
        postPatch = ''
          sed -i 's/SUBDIRS = .* examples/SUBDIRS = ./' Makefile.am || true
        '';
        nativeBuildInputs = with pkgs; [ autoreconfHook pkg-config ];
        buildInputs = xlibs ++ (with pkgs; [ font-util mkfontdir ]);
        configureFlags = [ "--with-examples=no" "--with-font=no" ];
        postFixup = ''
          if [ -f $out/lib/pkgconfig/dockapp.pc ]; then
            sed -i 's|^prefix=.*|prefix=${placeholder "out"}|' $out/lib/pkgconfig/dockapp.pc
          fi
        '';
        meta.license = lib.licenses.gpl2Plus;
      };

      # Plain autotools dockapp
      mkDockapp = { pname, extraBuildInputs ? [ ], ... }@args:
        stdenv.mkDerivation ({
          inherit version;
          src = dockapps-src;
          unpackPhase = unpackSub pname;
          nativeBuildInputs = with pkgs; [ autoreconfHook pkg-config ];
          buildInputs = xlibs ++ extraBuildInputs;
          env.NIX_CFLAGS_COMPILE = "-fcommon -std=gnu89";
          meta.license = lib.licenses.gpl2Plus;
        } // removeAttrs args [ "extraBuildInputs" ]);

      wmifs = mkDockapp { pname = "wmifs"; extraBuildInputs = [ libdockapp ]; };
      wmmemload = mkDockapp { pname = "wmmemload"; };
      wmCalClock = mkDockapp { pname = "wmCalClock"; };
      wmMatrix = mkDockapp {
        pname = "wmMatrix";
        extraBuildInputs = [ libdockapp ];
        nativeBuildInputs = [ pkgs.pkg-config ];
        installPhase = ''
          mkdir -p $out/bin $out/share/man/man1
          install -m 0755 wmMatrix $out/bin
          install -m 0644 wmMatrix.1 $out/share/man/man1
        '';
      };

      dockapps = pkgs.buildEnv {
        name = "dwm-dockapps";
        paths = [ wmifs wmmemload wmMatrix wmCalClock ];
      };

      dockmenu = pkgs.python3.withPackages (ps: with ps; [ xlib pillow cairosvg ]);
    in
    {
      packages.${system} = {
        inherit libdockapp wmifs wmmemload wmMatrix wmCalClock dockapps dockmenu;
        default = dockapps;
      };

      devShells.${system}.default = pkgs.mkShell {
        name = "dwm";
        buildInputs = with pkgs; [ libx11 libxinerama libxft libxcursor libxext imlib2 ];
      };
    };
}
