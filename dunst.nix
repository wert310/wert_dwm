with import <nixpkgs> {};

let
  beveledDunst = dunst.overrideAttrs (old: {
    postPatch = (old.postPatch or "") + ''
      echo "Injecting bevel..."

      substituteInPlace src/draw.c \
        --replace "render_content(c, cl, bg_width, bg_height, scale);" \
"render_content(c, cl, bg_width, bg_height, scale);

        /* --- bevel overlay --- */
        int fw = 2;
        if (fw > 0) {
            int x = 0;
            int y = 0;
            int w = bg_width;
            int h = bg_height;

            cairo_set_line_width(c, fw * scale);

            /* light top + left */
            cairo_set_source_rgba(c, 1.0, 1.0, 1.0, 0.6);
            cairo_move_to(c, x, y + fw / 2.0);
            cairo_line_to(c, x + w, y + fw / 2.0);
            cairo_stroke(c);

            cairo_move_to(c, x + fw / 2.0, y);
            cairo_line_to(c, x + fw / 2.0, y + h);
            cairo_stroke(c);

            /* dark bottom + right */
            cairo_set_source_rgba(c, 0.0, 0.0, 0.0, 0.6);
            cairo_move_to(c, x, y + h - fw / 2.0);
            cairo_line_to(c, x + w, y + h - fw / 2.0);
            cairo_stroke(c);

            cairo_move_to(c, x + w - fw / 2.0, y);
            cairo_line_to(c, x + w - fw / 2.0, y + h);
            cairo_stroke(c);
        }
        /* --- end bevel --- */"
    '';
  });
in

mkShell {
  buildInputs = [ beveledDunst ];
}
