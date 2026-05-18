#!/usr/bin/env nix-shell
#!nix-shell -p python3 python3Packages.xlib python3Packages.pillow -i python
"""dockmenu.py - A dockapp with 4 beveled buttons in a grid to call arbitrary commands"""

import sys
import os
import subprocess
import argparse
from Xlib import X, Xutil, display
from Xlib.ext import shape
from PIL import Image


# Colors from config.h
BG_COLOR = 0xfffdf6e3  # normbgcolor "#fdf6e3"
BORDER_COLOR = 0xff212121  # normbordercolor "#212121"
SEL_BG_COLOR = 0xff657b83  # selbgcolor "#657b83"

# Button grid layout (2x2, each 32x32 in a 64x64 window)
BUTTON_SIZE = 32
GRID_SIZE = 2


def multiply_color(col, factor):
    """Multiply color channels by factor (like dwm.c multiplycolor)"""
    r = int(((col >> 16) & 0xff) * factor)
    g = int(((col >> 8) & 0xff) * factor)
    b = int((col & 0xff) * factor)
    r = min(255, max(0, r))
    g = min(255, max(0, g))
    b = min(255, max(0, b))
    return (0xff << 24) | (r << 16) | (g << 8) | b


def get_icon_path(icon_name_or_file):
    """Get icon path - either return file if exists, or search icon theme"""
    if os.path.exists(icon_name_or_file):
        return icon_name_or_file
    
    # Try direct lookup in /usr/share/pixmaps first (prefer PNG)
    for ext in ['.png', '.xpm', '.svg']:
        path = f'/usr/share/pixmaps/{icon_name_or_file}{ext}'
        if os.path.exists(path):
            return path
    
    # Try to find icon in icon theme using gtk-update-icon-cache paths
    icon_paths = [
        '/usr/share/icons',
        os.path.expanduser('~/.icons'),
    ]
    
    # Common icon themes - prefer PNG over SVG
    themes = ['Adwaita', 'gnome', 'hicolor', 'breeze', 'elementary']
    
    # First pass: look for PNG files
    for icon_path in icon_paths:
        if not os.path.exists(icon_path):
            continue
        for theme in themes:
            theme_path = os.path.join(icon_path, theme)
            if not os.path.exists(theme_path):
                continue
            for root, dirs, files in os.walk(theme_path):
                for f in files:
                    if f.startswith(icon_name_or_file) and f.endswith('.png'):
                        return os.path.join(root, f)
    
    # Second pass: look for XPM files
    for icon_path in icon_paths:
        if not os.path.exists(icon_path):
            continue
        for theme in themes:
            theme_path = os.path.join(icon_path, theme)
            if not os.path.exists(theme_path):
                continue
            for root, dirs, files in os.walk(theme_path):
                for f in files:
                    if f.startswith(icon_name_or_file) and f.endswith('.xpm'):
                        return os.path.join(root, f)
    
    return None


def create_shape_mask(root, size=64):
    """Create shape mask for 4 buttons in 2x2 grid with small gaps"""
    bm = root.create_pixmap(64, 64, 1)
    gc = bm.create_gc()
    
    # Fill with black (opaque)
    gc.change(foreground=0)
    bm.fill_rectangle(gc, 0, 0, 64, 64)
    
    # Cut out gaps between buttons (white = transparent)
    gc.change(foreground=1)
    # Vertical gap
    bm.fill_rectangle(gc, 30, 2, 4, 60)
    # Horizontal gap
    bm.fill_rectangle(gc, 2, 30, 60, 4)
    
    return bm


def draw_button_background(pixmap, gc, x, y, size, pressed):
    """Draw a beveled button background (like dwm.c drawbeveledbackground but 1px)"""
    # Border color fill
    gc.change(foreground=BORDER_COLOR)
    pixmap.fill_rectangle(gc, x, y, size, size)
    
    # Main background
    gc.change(foreground=SEL_BG_COLOR)
    pixmap.fill_rectangle(gc, x + 1, y + 1, size - 2, size - 2)
    
    # Calculate highlight/shadow based on pressed state
    if pressed:
        highlight_factor = 0.5
        shadow_factor = 1.55
    else:
        highlight_factor = 1.55
        shadow_factor = 0.5
    
    highlight_color = multiply_color(SEL_BG_COLOR, highlight_factor)
    shadow_color = multiply_color(SEL_BG_COLOR, shadow_factor)
    
    # Highlight (top and left) - 1px lines
    gc.change(foreground=highlight_color)
    # Top edge
    pixmap.fill_rectangle(gc, x + 1, y + 1, size - 2, 1)
    # Left edge
    pixmap.fill_rectangle(gc, x + 1, y + 1, 1, size - 2)
    
    # Shadow (bottom and right) - 1px lines
    gc.change(foreground=shadow_color)
    # Bottom edge
    pixmap.fill_rectangle(gc, x + 1, y + size - 2, size - 2, 1)
    # Right edge
    pixmap.fill_rectangle(gc, x + size - 2, y + 1, 1, size - 2)
    
    # Outer highlight rectangle (draw top and left edges)
    gc.change(foreground=highlight_color)
    # Top edge of outer rect
    pixmap.fill_rectangle(gc, x + 1, y + 1, size - 3, 1)
    # Left edge of outer rect
    pixmap.fill_rectangle(gc, x + 1, y + 1, 1, size - 3)
    
    # Outer shadow lines
    gc.change(foreground=shadow_color)
    # Bottom outer
    pixmap.fill_rectangle(gc, x + 2, y + size - 2, size - 3, 1)
    # Right outer
    pixmap.fill_rectangle(gc, x + size - 2, y + 2, 1, size - 3)


def load_icon(icon_path, size=28):
    """Load icon and return as PIL Image, centered on transparent background"""
    if not icon_path:
        return None
    
    try:
        img = Image.open(icon_path).convert('RGBA')
        img.thumbnail((size, size), Image.Resampling.LANCZOS)
        return img
    except Exception as e:
        print(f"Error loading icon: {e}", file=sys.stderr)
        return None


def draw_icon_on_pixmap(pixmap, gc, icon_img, x, y, button_size):
    """Draw icon centered on button using put_pil_image"""
    if not icon_img:
        return
    
    # Composite onto background color for transparency
    bg = Image.new('RGB', icon_img.size, (101, 123, 131))  # SEL_BG_COLOR rgb
    bg.paste(icon_img, mask=icon_img.split()[3])
    
    # Calculate centered position
    ox = x + (button_size - icon_img.width) // 2
    oy = y + (button_size - icon_img.height) // 2
    
    # Put image directly onto pixmap
    pixmap.put_pil_image(gc, ox, oy, bg)


def get_button_index(x, y):
    """Get button index (0-3) from coordinates, or -1 if in gap"""
    # Check if in gap
    if 30 <= x < 34 or 30 <= y < 34:
        return -1
    
    row = 0 if y < 32 else 1
    col = 0 if x < 32 else 1
    return row * 2 + col


def main():
    p = argparse.ArgumentParser(description='Dockapp with 4 beveled buttons')
    p.add_argument('-b0', '--button0', nargs=2, metavar=('ICON', 'CMD'), help='Button 0 (top-left): icon and command')
    p.add_argument('-b1', '--button1', nargs=2, metavar=('ICON', 'CMD'), help='Button 1 (top-right): icon and command')
    p.add_argument('-b2', '--button2', nargs=2, metavar=('ICON', 'CMD'), help='Button 2 (bottom-left): icon and command')
    p.add_argument('-b3', '--button3', nargs=2, metavar=('ICON', 'CMD'), help='Button 3 (bottom-right): icon and command')
    p.add_argument('-display', dest='display', help='X display')
    args = p.parse_args()
    
    # Parse button configurations
    buttons = []
    for i in range(4):
        btn_arg = getattr(args, f'button{i}')
        if btn_arg:
            icon_name = btn_arg[0]
            cmd = btn_arg[1]
            icon_path = get_icon_path(icon_name)
            if not icon_path:
                print(f"Warning: icon '{icon_name}' not found for button {i}", file=sys.stderr)
            icon_img = load_icon(icon_path)
            if not icon_img and icon_path:
                print(f"Warning: failed to load icon '{icon_path}' for button {i}", file=sys.stderr)
            buttons.append({'icon': icon_img, 'command': cmd})
        else:
            buttons.append({'icon': None, 'command': None})
    
    try:
        disp = display.Display(args.display)
        screen = disp.screen()
        root = screen.root
        
        # Create windows with solid background
        win = root.create_window(0, 0, 64, 64, 0, screen.root_depth,
                                  X.InputOutput, X.CopyFromParent,
                                  background_pixel=BORDER_COLOR)
        icon_win = win.create_window(0, 0, 64, 64, 0, screen.root_depth,
                                      X.InputOutput, X.CopyFromParent,
                                      background_pixel=BORDER_COLOR)
        
        # Map icon window too
        icon_win.map()
        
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
        
        # Event mask
        em = (X.ExposureMask | X.ButtonPressMask | X.ButtonReleaseMask |
              X.EnterWindowMask | X.LeaveWindowMask | X.StructureNotifyMask |
              X.DestroyNotify)
        win.change_attributes(event_mask=em)
        icon_win.change_attributes(event_mask=em)
        
        # Apply shape mask if SHAPE extension is available
        try:
            # Initialize shape extension
            ext_info = disp.query_extension('SHAPE')
            if ext_info:
                shape.init(disp, ext_info)
                shape_bm = create_shape_mask(root)
                win.shape_mask(shape.SO.Set, shape.SK.Bounding, 0, 0, shape_bm)
                icon_win.shape_mask(shape.SO.Set, shape.SK.Bounding, 0, 0, shape_bm)
        except Exception:
            # SHAPE extension not available, continue without it
            pass
        
        # Create pixmap for double buffering
        pixmap = root.create_pixmap(64, 64, screen.root_depth)
        gc = pixmap.create_gc()
        # Fill pixmap with background color
        gc.change(foreground=BORDER_COLOR)
        pixmap.fill_rectangle(gc, 0, 0, 64, 64)
        
        # Track pressed button
        pressed_button = -1
        
        def render():
            """Render the current state to pixmap and copy to window"""
            for i in range(4):
                bx = (i % 2) * BUTTON_SIZE
                by = (i // 2) * BUTTON_SIZE
                is_pressed = (i == pressed_button)
                draw_button_background(pixmap, gc, bx, by, BUTTON_SIZE, is_pressed)
                draw_icon_on_pixmap(pixmap, gc, buttons[i]['icon'], bx, by, BUTTON_SIZE)
            
            win.copy_area(gc, pixmap, 0, 0, 64, 64, 0, 0)
            icon_win.copy_area(gc, pixmap, 0, 0, 64, 64, 0, 0)
            disp.flush()
        
        # Initial render
        render()
        
        # Map windows
        win.map()
        disp.flush()
        
        # Event loop
        while True:
            ev = disp.next_event()
            
            if ev.type == X.Expose:
                render()
            
            elif ev.type == X.ButtonPress:
                if ev.detail == 1:  # Left button
                    bx = ev.event_x
                    by = ev.event_y
                    btn_idx = get_button_index(bx, by)
                    if btn_idx >= 0 and buttons[btn_idx]['command']:
                        pressed_button = btn_idx
                        render()
            
            elif ev.type == X.ButtonRelease:
                if ev.detail == 1:  # Left button
                    if pressed_button >= 0:
                        bx = ev.event_x
                        by = ev.event_y
                        release_btn = get_button_index(bx, by)
                        if release_btn == pressed_button and buttons[pressed_button]['command']:
                            # Execute command on release if still on same button
                            cmd = buttons[pressed_button]['command']
                            try:
                                # First check if command exists
                                import shutil
                                cmd_name = cmd.split()[0] if cmd else ''
                                if not shutil.which(cmd_name):
                                    print(f"Warning: command '{cmd_name}' not found", file=sys.stderr)
                                else:
                                    subprocess.Popen(
                                        cmd,
                                        shell=True,
                                        stdout=subprocess.DEVNULL,
                                        stderr=subprocess.DEVNULL,
                                        start_new_session=True
                                    )
                            except Exception as e:
                                print(f"Warning: failed to execute command '{cmd}': {e}", file=sys.stderr)
                        pressed_button = -1
                        render()
            
            elif ev.type == X.LeaveNotify:
                # Cancel press on leave
                if pressed_button >= 0:
                    pressed_button = -1
                    render()
            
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
        import traceback
        print(f"Error: {e}", file=sys.stderr)
        traceback.print_exc()
        sys.exit(1)


if __name__ == '__main__':
    main()
