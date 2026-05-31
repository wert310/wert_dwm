#!/usr/bin/env nix-shell
#!nix-shell -p python3 python3Packages.xlib python3Packages.pillow -i python
"""dockbutton.py - A dockapp button for Window Maker with Pillow support"""

import sys, os, subprocess, argparse, struct
from Xlib import X, Xutil, display
from Xlib.ext import shape
from PIL import Image


def create_shape_bitmap(root, filename, size=50):
    """Create shape mask from image alpha channel using put_image"""
    bm = root.create_pixmap(64, 64, 1)
    gc = bm.create_gc()
    
    try:
        img = Image.open(filename).convert('RGBA')
        img.thumbnail((size, size), Image.Resampling.LANCZOS)
        
        # Create 1-bit mask: black (0) for opaque, white (1) for transparent
        # (XYBitmap format: 0=foreground/opaque, 1=background/transparent)
        mask = Image.new('1', (64, 64), 1)
        alpha = img.split()[3]
        threshold = alpha.point(lambda x: 0 if x >= 128 else 255)
        ox, oy = (64 - img.width) // 2, (64 - img.height) // 2
        mask.paste(threshold, (ox, oy))
        
        bm.put_pil_image(gc, 0, 0, mask)
    except:
        gc.change(foreground=1)
        bm.fill_rectangle(gc, 0, 0, 64, 64)
    
    return bm


def draw_icon(window, screen, filename, size=50):
    """Load image and draw using put_pil_image (fast, single X11 call)"""
    try:
        img = Image.open(filename).convert('RGBA')
        img.thumbnail((size, size), Image.Resampling.LANCZOS)
        
        # Composite onto black background to handle transparency
        bg = Image.new('RGB', img.size, (0, 0, 0))
        bg.paste(img, mask=img.split()[3])  # Use alpha as mask
        
        # Create pixmap and use put_pil_image
        pm = screen.root.create_pixmap(img.width, img.height, 24)
        gc = pm.create_gc()
        pm.put_pil_image(gc, 0, 0, bg)
        
        # Copy to window centered
        ox, oy = (64 - img.width) // 2, (64 - img.height) // 2
        window.copy_area(gc, pm, 0, 0, img.width, img.height, ox, oy)
        return pm  # Return pixmap for expose handling
    except Exception as e:
        print(f"Error: {e}", file=sys.stderr)
        return None


def main():
    p = argparse.ArgumentParser(description='Dockapp button for Window Maker')
    p.add_argument('-c', '--command', required=True, help='Command to execute')
    p.add_argument('-i', '--icon', help='Icon file (PNG, JPG, GIF, etc.)')
    p.add_argument('-s', '--size', type=int, default=50, help='Icon size (1-64)')
    p.add_argument('-display', dest='display', help='X display')
    args = p.parse_args()
    
    if not (1 <= args.size <= 64):
        print("Error: size must be 1-64", file=sys.stderr)
        sys.exit(1)
    if args.icon and not os.path.exists(args.icon):
        print(f"Error: icon not found: {args.icon}", file=sys.stderr)
        sys.exit(1)
    
    try:
        disp = display.Display(args.display)
        screen = disp.screen()
        root = screen.root
        
        # Create pixmap first and draw icon to it (like buttonmaker)
        icon_pixmap = None
        if args.icon:
            img = Image.open(args.icon).convert('RGBA')
            img.thumbnail((args.size, args.size), Image.Resampling.LANCZOS)
            
            # Composite onto black background
            bg = Image.new('RGB', img.size, (0, 0, 0))
            bg.paste(img, mask=img.split()[3])
            
            # Create pixmap and draw
            icon_pixmap = root.create_pixmap(img.width, img.height, 24)
            gc = icon_pixmap.create_gc()
            icon_pixmap.put_pil_image(gc, 0, 0, bg)
        
        # Create windows with ParentRelative background
        win = root.create_window(0, 0, 64, 64, 1, screen.root_depth,
            X.InputOutput, X.CopyFromParent, background_pixmap=X.ParentRelative)
        icon_win = win.create_window(0, 0, 64, 64, 1, screen.root_depth,
            X.InputOutput, X.CopyFromParent, background_pixmap=X.ParentRelative)
        
        # Set hints
        win.set_wm_normal_hints(
            flags=Xutil.USPosition | Xutil.USSize,
            x=0, y=0, width=64, height=64,
            min_width=64, min_height=64, max_width=64, max_height=64
        )
        win.set_wm_class(os.path.basename(sys.argv[0]), "DockApp")
        win.set_wm_name(os.path.basename(sys.argv[0]))
        win.set_wm_hints(
            flags=Xutil.StateHint | Xutil.IconWindowHint | Xutil.WindowGroupHint,
            initial_state=Xutil.WithdrawnState,
            icon_window=icon_win,
            window_group=win
        )
        win.set_wm_protocols([disp.intern_atom('WM_DELETE_WINDOW')])
        
        em = (X.ExposureMask | X.ButtonPressMask | X.ButtonReleaseMask | 
              X.StructureNotifyMask | X.DestroyNotify)
        win.change_attributes(event_mask=em)
        icon_win.change_attributes(event_mask=em)
        
        # Apply shape mask if SHAPE extension is available
        ext_info = disp.query_extension('SHAPE')
        if ext_info:
            # Check if already initialized (methods already registered)
            if not hasattr(win, 'shape_mask'):
                shape.init(disp, ext_info)
            try:
                bm = create_shape_bitmap(root, args.icon, args.size)
                win.shape_mask(shape.SO.Set, shape.SK.Bounding, 0, 0, bm)
                icon_win.shape_mask(shape.SO.Set, shape.SK.Bounding, 0, 0, bm)
            except Exception as e:
                print(f"Warning: failed to apply shape mask: {e}", file=sys.stderr)
        
        # Map windows
        win.map()
        #icon_win.map()
        disp.flush()
        
        # Event loop
        while True:
            ev = disp.next_event()
            if ev.type == X.Expose:
                # Redraw icon on expose
                if icon_pixmap:
                    ox, oy = (64 - img.width) // 2, (64 - img.height) // 2
                    icon_win.copy_area(gc, icon_pixmap, 0, 0, img.width, img.height, ox, oy)
                    disp.flush()
            elif ev.type == X.ButtonRelease:
                if ev.detail == 1:
                    if args.command:
                        subprocess.Popen(args.command, shell=True,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                            start_new_session=True)
            elif ev.type == X.ClientMessage:
                wp = disp.intern_atom('WM_PROTOCOLS')
                wd = disp.intern_atom('WM_DELETE_WINDOW')
                if ev.client_type == wp and ev.data.data32[0] == wd:
                    disp.close()
                    sys.exit(0)
            elif ev.type == X.DestroyNotify:
                disp.close()
                sys.exit(0)
                    
    except Exception as e:
        print(f"Error: {e}", file=sys.stderr)
        sys.exit(1)


if __name__ == '__main__':
    main()
