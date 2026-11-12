/* See LICENSE file for copyright and license details.
 *
 * dynamic window manager is designed like any other X client as well. It is
 * driven through handling X events. In contrast to other X clients, a window
 * manager selects for SubstructureRedirectMask on the root window, to receive
 * events about window (dis-)appearance.  Only one X connection at a time is
 * allowed to select for this event mask.
 *
 * The event handlers of dwm are organized in an array which is accessed
 * whenever a new event has been fetched. This allows event dispatching
 * in O(1) time.
 *
 * Each child of the root window is called a client, except windows which have
 * set the override_redirect flag.  Clients are organized in a linked client
 * list on each monitor, the focus history is remembered through a stack list
 * on each monitor. Each client contains a bit array to indicate the tags of a
 * client.
 *
 * Keys and tagging rules are organized as arrays and defined in config.h.
 *
 * To understand everything else, start reading main().
 */
#include <errno.h>
#include <locale.h>
#include <stdarg.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>
#include <limits.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/XKBlib.h>
#include <X11/Xproto.h>
#include <X11/Xutil.h>
#ifdef XINERAMA
#include <X11/extensions/Xinerama.h>
#endif /* XINERAMA */
#include <X11/extensions/shape.h>
#include <X11/extensions/Xrender.h>
#include <Imlib2.h>

/* macros */
#define BUTTONMASK              (ButtonPressMask|ButtonReleaseMask)
#define CLEANMASK(mask)         (mask & ~(numlockmask|LockMask) & (ShiftMask|ControlMask|Mod1Mask|Mod2Mask|Mod3Mask|Mod4Mask|Mod5Mask))
#define INTERSECT(x,y,w,h,m)    (MAX(0, MIN((x)+(w),(m)->wx+(m)->ww) - MAX((x),(m)->wx)) \
                                 * MAX(0, MIN((y)+(h),(m)->wy+(m)->wh) - MAX((y),(m)->wy)))
#define ISVISIBLE(C)            ((C->isdock) || (C->tags & C->mon->tagset[C->mon->seltags]))
#define LENGTH(X)               (sizeof X / sizeof X[0])
#define MAX(A, B)               ((A) > (B) ? (A) : (B))
#define MIN(A, B)               ((A) < (B) ? (A) : (B))
#define MOUSEMASK               (BUTTONMASK|PointerMotionMask)
#define WIDTH(X)                ((X)->w + 2 + gappx)
#define HEIGHT(X)               ((X)->h + (X)->bw + (bottompx+2) + gappx)
#define TAGMASK                 ((1 << LENGTH(tags)) - 1)
#define TEXTW(X)                (textnw(X, strlen(X)) + dc.font.height)
#define PAGERCW                 18      /* tag cell in the pager tile */
#define PAGERCH                 12
#define STATEAUTO(c)            (c->mon == selmon && c->mon->sel == c ? StateFocused : StateNormal)

/* enums */
enum { CurNormal, CurResize, CurMove, CurLast };        /* cursor */
enum { ColBorder, ColFG, ColBG, ColLast };              /* color */
enum { NetSupported, NetWMName, NetWMState,
       NetWMFullscreen, NetActiveWindow, NetWMWindowType,
       NetWMWindowTypeDialog, NetWMIcon, NetLast };     /* EWMH atoms */
enum { WMProtocols, WMDelete, WMState, WMTakeFocus, WMClient, WMLast }; /* default atoms */
enum { ClkTagBar, ClkLtSymbol, ClkStatusText, ClkWinTitle,
       ClkClientWin, ClkRootWin, ClkLast };             /* clicks */
enum BorderType { StateNormal, StateFocused };

typedef union {
  int i;
  unsigned int ui;
  float f;
  const void *v;
} Arg;

typedef struct {
  unsigned int click;
  unsigned int mask;
  unsigned int button;
  void (*func)(const Arg *arg);
  const Arg arg;
} Button;

typedef struct Monitor Monitor;
typedef struct Client Client;
struct Client {
  char name[256];
  float mina, maxa;
  int x, y, w, h;
  int oldx, oldy, oldw, oldh;
  int basew, baseh, incw, inch, maxw, maxh, minw, minh;
  int bw, oldbw;
  unsigned int tags;
  Bool isfixed, isfloating, isurgent, neverfocus, oldstate, isfullscreen;
  Bool isdock;
  Client *next;
  Client *snext;
  Client *docknext;
  Client *minimizednext;
  Monitor *mon;
  Window win;
  Window dockmain;   // Main window (from WMHints, may be 1x1 wrapper)
  Window dockicon;   // Icon window (icon_window from WMHints, or dockmain if none)
  Window minwin;     // Minimized tile window (None if not minimized)
};

typedef struct {
  int x, y, w, h;
  unsigned long norm[ColLast];
  unsigned long sel[ColLast];
  unsigned long well[ColLast];   // tags and status wells in the bar and pager tile
  Drawable drawable;
  GC gc;
  struct {
    int ascent;
    int descent;
    int height;
    XFontSet set;
    XFontStruct *xfont;
  } font;
} DC; /* draw context */

typedef struct {
  unsigned int mod;
  KeySym keysym;
  void (*func)(const Arg *);
  const Arg arg;
} Key;

typedef struct {
  const char *symbol;
  void (*arrange)(Monitor *);
} Layout;

typedef struct Pertag Pertag;
struct Monitor {
  char ltsymbol[16];
  float mfact;
  int nmaster;
  int num;
  int by;               /* bar geometry */
  int mx, my, mw, mh;   /* screen size */
  int wx, wy, ww, wh;   /* window area  */
  int wx_org, ww_org;   /* original window area (without dock) */
  int dockx, docky, dockw, dockh;
  unsigned int seltags;
  unsigned int sellt;
  unsigned int tagset[2];
  Bool showbar;
  Bool topbar;
  Client *clients;
  Client *sel;
  Client *stack;
  Client *dock;
  Client *minimized;       // Head of minimized windows list
  Monitor *next;
  Window barwin;
  Window pagerwin;         // dock tile with tags and mode while the bar is hidden
  int tabx, tabw;          // monocle tabs in the bar, tabw == 0 when not shown
  int scroll;              // scroller: strip offset of the visible area
  Window scrollwin[2];     // scroller: left/right buttons in the side gaps
  const Layout *lt[2];
  Pertag *pertag;
};

typedef struct {
  const char *class;
  const char *instance;
  const char *title;
  unsigned int tags;
  Bool isfloating;
  int monitor;
} Rule;

/* function declarations */
static void applyrules(Client *c);
static Bool applysizehints(Client *c, int *x, int *y, int *w, int *h, Bool interact);
static void arrange(Monitor *m);
static void arrangemon(Monitor *m);
static void attach(Client *c);
static void attachdock(Client *c);
static void attachdockfront(Client *c);
static void attachstack(Client *c);
static void attachminimized(Client *c);
static void detachminimized(Client *c);
static void detachdock(Client *c);
static void buttonpress(XEvent *e);
static void buttonrelease(XEvent *e);
static void checkotherwm(void);
static void cleanup(void);
static void cleanupmon(Monitor *mon);
static void clearurgent(Client *c);
static void clientmessage(XEvent *e);
static void configure(Client *c);
static void configurenotify(XEvent *e);
static void configurerequest(XEvent *e);
static Monitor *createmon(void);
static void destroynotify(XEvent *e);
static void detach(Client *c);
static void detachdock(Client *c);
static void detachstack(Client *c);
static void die(const char *errstr, ...);
static Monitor *dirtomon(int dir);
static void drawbar(Monitor *m);
static void drawbars(void);
static void drawpager(Monitor *m, unsigned int occ, unsigned int urg);
static void drawcentered(const char *text, int x, int y, int w, int h, unsigned long color);
static void drawdockbg(Window win);
static Bool isdockapp(Client *c);
static void drawsquare(Bool filled, Bool empty, Bool invert, unsigned long col[ColLast]);
static void drawtext(const char *text, unsigned long col[ColLast], Bool invert, Bool box);
static void drawwell(int x, int y, int w, int h, unsigned long color);
static void drawpanel(int x, int y, int w, int h);
static void drawgroove(int x, int y, int h);
static void drawbeveledbackground(Drawable d, int x, int y, int w, int h, Bool inverted);
static void drawwindowicon(Window win, Client *c, int x, int y, int w, int h);
static void drawminimizedtile(Client *c);
static void createminimizedtile(Client *c);
static void arrangeminimized(Monitor *m);
static void enternotify(XEvent *e);
static void expose(XEvent *e);
static void focus(Client *c);
static void focusin(XEvent *e);
static void focusmon(const Arg *arg);
static void focusstack(const Arg *arg);
static Bool bordershapematches(Client *c);
static unsigned long getcolor(const char *colstr);
static Bool getrootptr(int *x, int *y);
static long getstate(Window w);
static void minimize(Client *c);
static void restoreminimized(Client *c);
static void minimizesel(const Arg *arg);
static void restorespecificminimized(const Arg *arg);
static Bool gettextprop(Window w, Atom atom, char *text, unsigned int size);
static void grabbuttons(Client *c, Bool focused);
static void grabkeys(void);
static void incnmaster(const Arg *arg);
static void initfont(const char *fontstr);
static void keypress(XEvent *e);
static void killclient(const Arg *arg);
static void layoutmenu(const Arg *arg);
static void grabbarcursor(Client *c);
static void leavenotify(XEvent *e);
static void ungrabbarcursor(void);
static Bool overclosebutton(Client *c, int x, int y);
static Bool overminimizebutton(Client *c, int x, int y);
static Bool overbottomright(Client *c, int x, int y);
static Bool overtitleregion(Client *c, int x, int y);
static void manage(Window w, XWindowAttributes *wa);
static void arrangedock(Monitor *m);
static void updatedockpos(Monitor *m);
static Window createdockparent(Client *c);
static void mappingnotify(XEvent *e);
static void maprequest(XEvent *e);
static void monocle(Monitor *m);
static void motionnotify(XEvent *e);
static void moveresize(const Arg *arg);
static void movemouse(const Arg *arg);
unsigned long multiplycolor(unsigned long col, double fact);
static Client *nexttiled(Client *c);
static void pop(Client *);
static void propertynotify(XEvent *e);
static void quit(const Arg *arg);
static Monitor *recttomon(int x, int y, int w, int h);
static void resize(Client *c, int x, int y, int w, int h, Bool interact);
static void resizeclient(Client *c, int x, int y, int w, int h);
static void resizemouse(const Arg *arg);
static void restack(Monitor *m);
static void run(void);
static void scan(void);
static Bool sendevent(Client *c, Atom proto);
static void scroller(Monitor *m);
static void scrollbuttons(Monitor *m, Bool left, Bool right);
static void sendmon(Client *c, Monitor *m);
static void shapenotify(XEvent *e);
static void setborder(Client *c, enum BorderType state);
static void setshape(Client *c);
static void shaperect(Client *c, XRectangle *r);
static void setclientstate(Client *c, long state);
static void persist(Client *c);
static void setfocus(Client *c);
static void setfullscreen(Client *c, Bool fullscreen);
static void setlayout(const Arg *arg);
static void setmfact(const Arg *arg);
static void setup(void);
static void showhide(Client *c);
static void sigchld(int unused);
static void spawn(const Arg *arg);
static void tag(const Arg *arg);
static void tagmon(const Arg *arg);
static int textnw(const char *text, unsigned int len);
static void tile(Monitor *);
static void togglebar(const Arg *arg);
static void togglefloating(const Arg *arg);
static void togglescratch(const Arg *arg);
static void toggletag(const Arg *arg);
static void toggleview(const Arg *arg);
static void unfocus(Client *c, Bool setfocus);
static void unmanage(Client *c, Bool destroyed);
static void unmapnotify(XEvent *e);
static Bool updategeom(void);
static void updatebarpos(Monitor *m);
static void updatebars(void);
static void updatenumlockmask(void);
static void updatesizehints(Client *c);
static void updatestatus(void);
static void updatewindowtype(Client *c);
static void updatetitle(Client *c);
static void updatewmhints(Client *c);
static void view(const Arg *arg);
static Client *wintoclient(Window w);
static Monitor *wintomon(Window w);
static int xerror(Display *dpy, XErrorEvent *ee);
static int xerrordummy(Display *dpy, XErrorEvent *ee);
static int xerrorstart(Display *dpy, XErrorEvent *ee);
static void zoom(const Arg *arg);

/* variables */
static const char broken[] = "broken";
static char stext[256];
static int screen;
static int sw, sh;           /* X display screen geometry width, height */
static int bh, blw = 0;      /* bar geometry */
static int (*xerrorxlib)(Display *, XErrorEvent *);
static unsigned int numlockmask = 0;
static int shape_event_base = -1;
static void (*handler[LASTEvent]) (XEvent *) = {
  [ButtonPress] = buttonpress,
  [ButtonRelease] = buttonrelease,
  [ClientMessage] = clientmessage,
  [ConfigureRequest] = configurerequest,
  [ConfigureNotify] = configurenotify,
  [DestroyNotify] = destroynotify,
  [EnterNotify] = enternotify,
  [Expose] = expose,
  [FocusIn] = focusin,
  [KeyPress] = keypress,
  [LeaveNotify] = leavenotify,
  [MappingNotify] = mappingnotify,
  [MapRequest] = maprequest,
  [MotionNotify] = motionnotify,
  [PropertyNotify] = propertynotify,
  [UnmapNotify] = unmapnotify
};
static Atom wmatom[WMLast], netatom[NetLast];
static Bool running = True;
static Bool barcursorgrabbed = False;
static Client *barcursorclient = NULL;
static Client *closepressedclient = NULL;
static Client *minimizepressedclient = NULL;
static Client *minimizedtilepressedclient = NULL;
static Cursor cursor[CurLast];
static Display *dpy;
static DC dc;
static Monitor *mons = NULL, *selmon = NULL;
static Window root;

/* configuration, allows nested code to access above variables */
#include "config.h"

struct Pertag {
  unsigned int curtag, prevtag;              /* current and previous tag */
  int nmasters[LENGTH(tags) + 1];            /* number of windows in master area */
  float mfacts[LENGTH(tags) + 1];            /* mfacts per tag */
  unsigned int sellts[LENGTH(tags) + 1];     /* selected layouts */
  const Layout *ltidxs[LENGTH(tags) + 1][2]; /* matrix of tags and layouts indexes */
};

static unsigned int scratchtag = 1 << LENGTH(tags);

/* compile-time check if all tags fit into an unsigned int bit array. */
struct NumTags { char limitexceeded[LENGTH(tags) > 31 ? -1 : 1]; };

/* function implementations */
void applyrules(Client *c) {
  if(c->isdock) {
    c->isfloating = True;
    c->tags = ~0;
    return;
  }

  const char *class, *instance;
  unsigned int i;
  const Rule *r;
  Monitor *m;
  XClassHint ch = { NULL, NULL };

  /* rule matching */
  c->isfloating = c->tags = 0;
  XGetClassHint(dpy, c->win, &ch);
  class    = ch.res_class ? ch.res_class : broken;
  instance = ch.res_name  ? ch.res_name  : broken;

  for(i = 0; i < LENGTH(rules); i++) {
    r = &rules[i];
    if((!r->title || strstr(c->name, r->title))
       && (!r->class || strstr(class, r->class))
       && (!r->instance || strstr(instance, r->instance)))
      {
        c->isfloating = r->isfloating;
        c->tags |= r->tags;
        for(m = mons; m && m->num != r->monitor; m = m->next);
        if(m)
          c->mon = m;
      }
  }
  if(ch.res_class)
    XFree(ch.res_class);
  if(ch.res_name)
    XFree(ch.res_name);
  c->tags = c->tags & TAGMASK ? c->tags & TAGMASK : c->mon->tagset[c->mon->seltags];
}

Bool applysizehints(Client *c, int *x, int *y, int *w, int *h, Bool interact) {
  Bool baseismin;
  Monitor *m = c->mon;

  /* set minimum possible */
  *w = MAX(1, *w);
  *h = MAX(1, *h);
  if(interact) {
    if(*x > sw)
      *x = sw - WIDTH(c);
    if(*y > sh)
      *y = sh - HEIGHT(c);
    if(*x + *w + 2 * c->bw < 0)
      *x = 0;
    if(*y + *h + 2 * c->bw < 0)
      *y = 0;
  }
  else {
    if(*x >= m->wx + m->ww)
      *x = m->wx + m->ww - WIDTH(c);
    if(*y >= m->wy + m->wh)
      *y = m->wy + m->wh - HEIGHT(c);
    if(*x + *w + 2 * c->bw <= m->wx)
      *x = m->wx;
    if(*y + *h + 2 * c->bw <= m->wy)
      *y = m->wy;
  }
  if(*h < bh)
    *h = bh;
  if(*w < bh)
    *w = bh;
  if(resizehints || c->isfloating || !c->mon->lt[c->mon->sellt]->arrange) {
    /* see last two sentences in ICCCM 4.1.2.3 */
    baseismin = c->basew == c->minw && c->baseh == c->minh;
    if(!baseismin) { /* temporarily remove base dimensions */
      *w -= c->basew;
      *h -= c->baseh;
    }
    /* adjust for aspect limits */
    if(c->mina > 0 && c->maxa > 0) {
      if(c->maxa < (float)*w / *h)
        *w = *h * c->maxa + 0.5;
      else if(c->mina < (float)*h / *w)
        *h = *w * c->mina + 0.5;
    }
    if(baseismin) { /* increment calculation requires this */
      *w -= c->basew;
      *h -= c->baseh;
    }
    /* adjust for increment value */
    if(c->incw)
      *w -= *w % c->incw;
    if(c->inch)
      *h -= *h % c->inch;
    /* restore base dimensions */
    *w = MAX(*w + c->basew, c->minw);
    *h = MAX(*h + c->baseh, c->minh);
    if(c->maxw)
      *w = MIN(*w, c->maxw);
    if(c->maxh)
      *h = MIN(*h, c->maxh);
  }
  return *x != c->x || *y != c->y || *w != c->w || *h != c->h;
}

void arrange(Monitor *m) {
  if(m) {
    showhide(m->stack);
    arrangedock(m);
    arrangeminimized(m);
  }
  else for(m = mons; m; m = m->next) {
         showhide(m->stack);
         arrangedock(m);
         arrangeminimized(m);
       }
  if(m)
    arrangemon(m);
  else for(m = mons; m; m = m->next)
         arrangemon(m);
}

void arrangemon(Monitor *m) {
  strncpy(m->ltsymbol, m->lt[m->sellt]->symbol, sizeof m->ltsymbol);
  if(m->lt[m->sellt]->arrange != scroller)
    scrollbuttons(m, False, False);
  if(m->lt[m->sellt]->arrange)
    m->lt[m->sellt]->arrange(m);
  restack(m);
}

void attach(Client *c) {
  Client *s = c->mon->sel;

  if(c->mon->lt[c->mon->sellt]->arrange == scroller && s && s != c && !s->isdock && ISVISIBLE(s)) {
    c->next = s->next; /* scroller: new column right after the focused one */
    s->next = c;
    return;
  }
  c->next = c->mon->clients;
  c->mon->clients = c;
}

void attachstack(Client *c) {
  c->snext = c->mon->stack;
  c->mon->stack = c;
}

void attachdock(Client *c) {
  Client **tc;
  for(tc = &c->mon->dock; *tc; tc = &(*tc)->docknext);
  *tc = c;
  c->docknext = NULL;
}

void attachdockfront(Client *c) {
  c->docknext = c->mon->dock;
  c->mon->dock = c;
}

void detachdock(Client *c) {
  Client **tc;
  for(tc = &c->mon->dock; *tc && *tc != c; tc = &(*tc)->docknext);
  *tc = c->docknext;
  c->docknext = NULL;
}

void attachminimized(Client *c) {
  c->minimizednext = NULL;
  Client **tc;
  for(tc = &c->mon->minimized; *tc; tc = &(*tc)->minimizednext);
  *tc = c;
}

void detachminimized(Client *c) {
  Client **tc;
  for(tc = &c->mon->minimized; *tc && *tc != c; tc = &(*tc)->minimizednext);
  *tc = c->minimizednext;
  c->minimizednext = NULL;
}

Bool isdockapp(Client *c) {
  XWMHints *wmh;

  if(!(wmh = XGetWMHints(dpy, c->win)))
    return False;

  Bool has_icon = (wmh->flags & IconWindowHint) && wmh->icon_window != None;
  Bool is_small = (c->w <= 64 && c->h <= 64);

  XFree(wmh);

  return has_icon && is_small;
}

void updatedockpos(Monitor *m) {
  // Always initialize from physical monitor size
  m->ww_org = m->mw;
  m->wx_org = m->mx;

  // Count dockapps
  int dockcount = 0;
  Client *c;
  for(c = m->dock; c; c = c->docknext)
    dockcount++;

  // Count minimized windows
  int mincount = 0;
  for(c = m->minimized; c; c = c->minimizednext)
    mincount++;

  // Only reduce window area if there are dockapps OR minimized windows,
  // or the bar is hidden and its pager tile sits on top of the dock
  if(dockcount > 0 || mincount > 0 || !m->showbar) {
    // Set dock geometry (only if dockapps exist)
    if(dockcount > 0) {
      m->dockw = 64;
      m->dockh = m->mh;
      m->dockx = m->mx + m->mw - m->dockw;
      m->docky = m->my + (m->showbar ? 0 : 64); // full height, the bar floats left of it
    } else {
      m->dockw = 0;
      m->dockh = 0;
      m->dockx = 0;
      m->docky = 0;
    }

    // Reduce window area for tiling (reserve 64px on right)
    m->ww = m->ww_org - 64;
    m->wx = m->wx_org;
  } else {
    // No dockapps or minimized windows
    m->dockw = 0;
    m->dockh = 0;
    m->dockx = 0;
    m->docky = 0;

    // Restore full window area
    m->ww = m->ww_org;
    m->wx = m->wx_org;
  }
}

void arrangedock(Monitor *m) {
  Client *c;
  int y = m->docky;

  for(c = m->dock; c; c = c->docknext) {
    c->bw = 0;
    c->x = m->dockx;
    c->y = y;
    XMoveResizeWindow(dpy, c->win, m->dockx, y, 64, 64);
    y += 64;
  }
}

void buttonpress(XEvent *e) {
  unsigned int i, x, click;
  Arg arg = {0};
  Client *c;
  Bool closehit;
  Bool wasfocused;
  Monitor *m;
  XButtonPressedEvent *ev = &e->xbutton;

  // fprintf(stderr,
  //         "dwm click: win=0x%lx button=%u state=0x%x local=(%d,%d) root=(%d,%d)\n",
  //         ev->window, ev->button, ev->state, ev->x, ev->y, ev->x_root, ev->y_root);
  // fflush(stderr);
  click = ClkRootWin;
  /* focus monitor if necessary */
  if((m = wintomon(ev->window)) && m != selmon) {
    unfocus(selmon->sel, True);
    selmon = m;
    focus(NULL);
  }
  if(ev->window == selmon->barwin) {
    i = 0;
    x = barmargin + 2;
    do
      x += TEXTW(tags[i]);
    while(ev->x >= x && ++i < LENGTH(tags));
    if(i < LENGTH(tags)) {
      click = ClkTagBar;
      arg.ui = 1 << i;
    }
    else if(ev->x < x + 1 + 3 + blw)
      click = ClkLtSymbol;
    else if(ev->x >= selmon->ww - barmargin - 2 - TEXTW(stext))
      click = ClkStatusText;
    else if(ev->button == Button1 && selmon->tabw
            && (int)ev->x >= selmon->tabx && (int)ev->x < selmon->tabx + selmon->tabw) {
      // monocle tab: focus that window
      int n, t;
      for(n = 0, c = nexttiled(selmon->clients); c; c = nexttiled(c->next), n++);
      t = (ev->x - selmon->tabx) * n / selmon->tabw;
      for(c = nexttiled(selmon->clients); c && t--; c = nexttiled(c->next));
      if(c) {
        focus(c);
        if(selmon->lt[selmon->sellt]->arrange == scroller)
          arrangemon(selmon);
        else
          restack(selmon);
      }
      return;
    }
    else
      click = ClkWinTitle;
  }
  else if(ev->window == selmon->scrollwin[0] || ev->window == selmon->scrollwin[1]) {
    // scroller buttons: focus the column next to the one the scroller follows
    Client *s, *p;

    for(s = selmon->stack; s && (s->isfloating || !ISVISIBLE(s)); s = s->snext);
    for(p = NULL, c = nexttiled(selmon->clients); c && c != s; p = c, c = nexttiled(c->next));
    if(ev->button == Button1 && (c = ev->window == selmon->scrollwin[1] ? (c ? nexttiled(c->next) : NULL) : p)) {
      focus(c);
      arrangemon(selmon);
    }
    return;
  }
  else if(ev->window == selmon->pagerwin) {
    if(ev->y >= 4 + 3*PAGERCH + 2)
      click = ClkLtSymbol;
    else if(ev->x >= 5 && ev->x < 5 + 3*PAGERCW && ev->y >= 5) {
      click = ClkTagBar;
      arg.ui = 1 << ((ev->x - 5) / PAGERCW + 3 * ((ev->y - 5) / PAGERCH));
    }
  }
  else {
    for(m = mons; m; m = m->next) {
      for(c = m->minimized; c; c = c->minimizednext) {
        if(ev->window == c->minwin) {
          minimizedtilepressedclient = c;
          drawminimizedtile(c);
          return;
        }
      }
    }
  }
  if((c = wintoclient(ev->window))) {
    wasfocused = c == selmon->sel;
    if(!c->isdock)
      focus(c);
    if(ev->button == Button1 && CLEANMASK(ev->state) == 0 && !c->isdock) {
      if(overtitleregion(c, ev->x, ev->y)) {
        closehit = overclosebutton(c, ev->x, ev->y);
        if(closepressedclient && closepressedclient != c) {
          Client *oldc = closepressedclient;
          closepressedclient = NULL;
          setborder(oldc, STATEAUTO(oldc));
        }
        if(minimizepressedclient && minimizepressedclient != c) {
          Client *oldc = minimizepressedclient;
          minimizepressedclient = NULL;
          setborder(oldc, STATEAUTO(oldc));
        }
        if(closehit) {
          closepressedclient = c;
          setborder(c, STATEAUTO(c));
          grabbarcursor(c);
          XAllowEvents(dpy, AsyncPointer, ev->time);
          return;
        }
        if(overminimizebutton(c, ev->x, ev->y)) {
          minimizepressedclient = c;
          setborder(c, STATEAUTO(c));
          grabbarcursor(c);
          XAllowEvents(dpy, AsyncPointer, ev->time);
          return;
        }
        grabbarcursor(c);
        selmon->sel = c;
        movemouse(NULL);
        ungrabbarcursor();
        return;
      }
      if(overbottomright(c, ev->x, ev->y)) {
        selmon->sel = c;
        resizemouse(NULL);
        return;
      }
      if(wasfocused) {
        XAllowEvents(dpy, ReplayPointer, ev->time);
        return;
      }
    }
    click = ClkClientWin;
  }
  // fprintf(stderr, "dwm click: dispatch click=%u\n", click);
  // fflush(stderr);
  for(i = 0; i < LENGTH(buttons); i++)
    if(click == buttons[i].click && buttons[i].func && buttons[i].button == ev->button
       && CLEANMASK(buttons[i].mask) == CLEANMASK(ev->state))
      buttons[i].func(click == ClkTagBar && buttons[i].arg.i == 0 ? &arg : &buttons[i].arg);
}

void buttonrelease(XEvent *e) {
  Client *c;
  int x, y;
  XButtonReleasedEvent *ev = &e->xbutton;
  Monitor *m;

  // fprintf(stderr,
  //         "dwm release: win=0x%lx button=%u state=0x%x local=(%d,%d) root=(%d,%d) pressed=0x%lx hover=0x%lx\n",
  //         ev->window, ev->button, ev->state, ev->x, ev->y, ev->x_root, ev->y_root,
  //         closepressedclient ? closepressedclient->win : 0,
  //         barcursorclient ? barcursorclient->win : 0);
  // fflush(stderr);
  if(ev->button != Button1)
    return;

  for(m = mons; m; m = m->next) {
    for(c = m->minimized; c; c = c->minimizednext) {
      if(ev->window == c->minwin) {
        Client *pressed = minimizedtilepressedclient;
        minimizedtilepressedclient = NULL;
        if(ev->x >= 0 && ev->x < 64 && ev->y >= 0 && ev->y < 64) {
          restoreminimized(c);
        } else {
          if(pressed == c)
            drawminimizedtile(c);
        }
        return;
      }
    }
  }

  if((c = closepressedclient)) {
    closepressedclient = NULL;
    setborder(c, STATEAUTO(c));
    if(ev->window == c->win) {
      x = ev->x;
      y = ev->y;
    } else {
      x = ev->x_root - c->x;
      y = ev->y_root - c->y;
    }
    // fprintf(stderr, "dwm release: close client=0x%lx local=(%d,%d) close=%d title=%d\n",
    //         c->win, x, y, overclosebutton(c, x, y), overtitleregion(c, x, y));
    // fflush(stderr);
    if(overclosebutton(c, x, y)) {
      ungrabbarcursor();
      killclient(NULL);
      return;
    }
    if(overtitleregion(c, x, y))
      grabbarcursor(c);
    else
      ungrabbarcursor();
    return;
  }

  if((c = minimizepressedclient)) {
    Client *minc = minimizepressedclient;
    minimizepressedclient = NULL;
    setborder(minc, STATEAUTO(minc));
    if(ev->window == minc->win) {
      x = ev->x;
      y = ev->y;
    } else {
      x = ev->x_root - minc->x;
      y = ev->y_root - minc->y;
    }
    if(overminimizebutton(minc, x, y)) {
      ungrabbarcursor();
      minimize(minc);
      return;
    }
    if(overtitleregion(minc, x, y))
      grabbarcursor(minc);
    else
      ungrabbarcursor();
    return;
  }

  if(!(c = barcursorclient))
    return;

  if(ev->window == c->win) {
    x = ev->x;
    y = ev->y;
  } else {
    x = ev->x_root - c->x;
    y = ev->y_root - c->y;
  }
  // fprintf(stderr, "dwm release: hover client=0x%lx local=(%d,%d) title=%d\n",
  //         c->win, x, y, overtitleregion(c, x, y));
  // fflush(stderr);
  if(overtitleregion(c, x, y) || overbottomright(c, x, y))
    grabbarcursor(c);
  else
    ungrabbarcursor();
}

void checkotherwm(void) {
  xerrorxlib = XSetErrorHandler(xerrorstart);
  /* this causes an error if some other window manager is running */
  XSelectInput(dpy, DefaultRootWindow(dpy), SubstructureRedirectMask);
  XSync(dpy, False);
  XSetErrorHandler(xerror);
  XSync(dpy, False);
}

void cleanup(void) {
  Arg a = {.ui = ~0};
  Layout foo = { "", NULL };
  Monitor *m;
  Client *c;

  view(&a);
  selmon->lt[selmon->sellt] = &foo;
  for(m = mons; m; m = m->next) {
    while(m->minimized) {
      c = m->minimized;
      if(c->minwin != None)
        XDestroyWindow(dpy, c->minwin);
      detachminimized(c);
      free(c);
    }
  }
  for(m = mons; m; m = m->next)
    while(m->stack)
      unmanage(m->stack, False);
  if(dc.font.set)
    XFreeFontSet(dpy, dc.font.set);
  else
    XFreeFont(dpy, dc.font.xfont);
  XUngrabKey(dpy, AnyKey, AnyModifier, root);
  XFreePixmap(dpy, dc.drawable);
  XFreeGC(dpy, dc.gc);
  XFreeCursor(dpy, cursor[CurNormal]);
  XFreeCursor(dpy, cursor[CurResize]);
  XFreeCursor(dpy, cursor[CurMove]);
  while(mons)
    cleanupmon(mons);
  XSync(dpy, False);
  XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
}

void cleanupmon(Monitor *mon) {
  Monitor *m;

  if(mon == mons)
    mons = mons->next;
  else {
    for(m = mons; m && m->next != mon; m = m->next);
    m->next = mon->next;
  }
  XUnmapWindow(dpy, mon->barwin);
  XDestroyWindow(dpy, mon->barwin);
  XUnmapWindow(dpy, mon->pagerwin);
  XDestroyWindow(dpy, mon->pagerwin);
  XDestroyWindow(dpy, mon->scrollwin[0]);
  XDestroyWindow(dpy, mon->scrollwin[1]);
  free(mon);
}

void clearurgent(Client *c) {
  XWMHints *wmh;

  c->isurgent = False;
  if(!(wmh = XGetWMHints(dpy, c->win)))
    return;
  wmh->flags &= ~XUrgencyHint;
  XSetWMHints(dpy, c->win, wmh);
  XFree(wmh);
}

void clientmessage(XEvent *e) {
  XClientMessageEvent *cme = &e->xclient;
  Client *c = wintoclient(cme->window);

  if(!c)
    return;
  if(cme->message_type == netatom[NetWMState]) {
    if(cme->data.l[1] == netatom[NetWMFullscreen] || cme->data.l[2] == netatom[NetWMFullscreen])
      setfullscreen(c, (cme->data.l[0] == 1 /* _NET_WM_STATE_ADD    */
                        || (cme->data.l[0] == 2 /* _NET_WM_STATE_TOGGLE */ && !c->isfullscreen)));
  }
  else if(cme->message_type == netatom[NetActiveWindow]) {
    if(!ISVISIBLE(c)) {
      c->mon->seltags ^= 1;
      c->mon->tagset[c->mon->seltags] = c->tags;
    }
    // thiscomment fixes qt apps switch to master on mouse click
    // pop(c);
  }
}

void configure(Client *c) {
  XConfigureEvent ce;

  ce.type = ConfigureNotify;
  ce.display = dpy;
  ce.event = c->win;
  ce.window = c->win;
  ce.x = c->x;
  ce.y = c->y;
  ce.width = c->w;
  ce.height = c->h;
  ce.border_width = c->bw;
  ce.above = None;
  ce.override_redirect = False;
  XSendEvent(dpy, c->win, False, StructureNotifyMask, (XEvent *)&ce);
  setborder(c, STATEAUTO(c));
}

void configurenotify(XEvent *e) {
  Monitor *m;
  XConfigureEvent *ev = &e->xconfigure;
  Bool dirty;
  Client *c = wintoclient(ev->window);

  if(ev->window == root) {
    dirty = (sw != ev->width);
    sw = ev->width;
    sh = ev->height;
    if(updategeom() || dirty) {
      if(dc.drawable != 0)
        XFreePixmap(dpy, dc.drawable);
      dc.drawable = XCreatePixmap(dpy, root, sw, bh, DefaultDepth(dpy, screen));
      updatebars();
      for(m = mons; m; m = m->next)
        XMoveResizeWindow(dpy, m->barwin, m->wx_org, m->by, m->ww_org, bh);
      focus(NULL);
      arrange(NULL);
    }
  } else if (c) {
    setborder(c, STATEAUTO(c));
  }
}

void configurerequest(XEvent *e) {
  Client *c;
  Monitor *m;
  XConfigureRequestEvent *ev = &e->xconfigurerequest;
  XWindowChanges wc;

  if((c = wintoclient(ev->window))) {
    if(ev->value_mask & CWBorderWidth)
      c->bw = ev->border_width;
    else if(c->isfloating || !selmon->lt[selmon->sellt]->arrange) {
      m = c->mon;
      if(ev->value_mask & CWX) {
        c->oldx = c->x;
        c->x = m->mx + ev->x;
      }
      if(ev->value_mask & CWY) {
        c->oldy = c->y;
        c->y = m->my + ev->y;
      }
      if(ev->value_mask & CWWidth) {
        c->oldw = c->w;
        c->w = ev->width;
      }
      if(ev->value_mask & CWHeight) {
        c->oldh = c->h;
        c->h = ev->height;
      }
      if((c->x + c->w) > m->mx + m->mw && c->isfloating)
        c->x = m->mx + (m->mw / 2 - WIDTH(c) / 2); /* center in x direction */
      if((c->y + c->h) > m->my + m->mh && c->isfloating)
        c->y = m->my + (m->mh / 2 - HEIGHT(c) / 2); /* center in y direction */
      if((ev->value_mask & (CWX|CWY)) && !(ev->value_mask & (CWWidth|CWHeight)))
        configure(c);
      if(ISVISIBLE(c))
        XMoveResizeWindow(dpy, c->win, c->x, c->y, c->w, c->h);
    }
    else
      configure(c);
  }
  else {
    wc.x = ev->x;
    wc.y = ev->y;
    wc.width = ev->width;
    wc.height = ev->height;
    wc.border_width = ev->border_width;
    wc.sibling = ev->above;
    wc.stack_mode = ev->detail;
    XConfigureWindow(dpy, ev->window, ev->value_mask, &wc);
  }
  XSync(dpy, False);
}

Monitor *createmon(void) {
  Monitor *m;
  int i;

  if(!(m = (Monitor *)calloc(1, sizeof(Monitor))))
    die("fatal: could not malloc() %u bytes\n", sizeof(Monitor));
  m->tagset[0] = m->tagset[1] = 1;
  m->mfact = mfact;
  m->nmaster = nmaster;
  m->showbar = showbar;
  m->topbar = topbar;
  m->lt[0] = &layouts[0];
  m->lt[1] = &layouts[1 % LENGTH(layouts)];
  strncpy(m->ltsymbol, layouts[0].symbol, sizeof m->ltsymbol);
  m->dock = NULL;
  m->dockx = m->docky = m->dockw = m->dockh = 0;
  m->wx_org = m->ww_org = 0;

  if(!(m->pertag = (Pertag *)calloc(1, sizeof(Pertag))))
    die("fatal: could not malloc() %u bytes\n", sizeof(Pertag));
  m->pertag->curtag = m->pertag->prevtag = 1;
  for(i=0; i <= LENGTH(tags); i++) {
    m->pertag->nmasters[i] = m->nmaster;
    m->pertag->mfacts[i] = m->mfact;
    m->pertag->ltidxs[i][0] = m->lt[0];
    m->pertag->ltidxs[i][1] = m->lt[1];
    m->pertag->sellts[i] = m->sellt;
  }

  return m;
}

void destroynotify(XEvent *e) {
  Client *c;
  XDestroyWindowEvent *ev = &e->xdestroywindow;

  if((c = wintoclient(ev->window))) {
    if(c->isdock && (ev->window == c->dockicon || ev->window == c->dockmain)) {
      XGrabServer(dpy);
      XSetErrorHandler(xerrordummy);
      XDestroyWindow(dpy, c->win);
      XSync(dpy, False);
      XSetErrorHandler(xerror);
      XUngrabServer(dpy);
      unmanage(c, True);
      return;
    }
    unmanage(c, True);
  }
}

void detach(Client *c) {
  Client **tc;

  for(tc = &c->mon->clients; *tc && *tc != c; tc = &(*tc)->next);
  *tc = c->next;
}

void detachstack(Client *c) {
  Client **tc, *t;

  for(tc = &c->mon->stack; *tc && *tc != c; tc = &(*tc)->snext);
  *tc = c->snext;

  if(c == c->mon->sel) {
    for(t = c->mon->stack; t && !ISVISIBLE(t); t = t->snext);
    c->mon->sel = t;
  }
}

void die(const char *errstr, ...) {
  va_list ap;

  va_start(ap, errstr);
  vfprintf(stderr, errstr, ap);
  va_end(ap);
  exit(EXIT_FAILURE);
}

Monitor *dirtomon(int dir) {
  Monitor *m = NULL;

  if(dir > 0) {
    if(!(m = selmon->next))
      m = mons;
  }
  else if(selmon == mons)
    for(m = mons; m->next; m = m->next);
  else
    for(m = mons; m->next != selmon; m = m->next);
  return m;
}

void drawbar(Monitor *m) {
  int x, w, n, t;
  unsigned int i, occ = 0, urg = 0;
  unsigned long *col;
  Client *c;
  // floating panel: outline + bevel, wells directly inside the bevel
  // ends before the dock column, if any (m->ww excludes it)
  XRectangle panel = { barmargin, m->topbar ? barmargin : 0, m->ww - 2*barmargin, dc.h + 4 };

  for(c = m->clients; c; c = c->next) {
    occ |= c->tags;
    if(c->isurgent)
      urg |= c->tags;
  };
  if(!m->showbar) {
    drawpager(m, occ, urg);
    return;
  }
  XUnmapWindow(dpy, m->pagerwin);

  XShapeCombineRectangles(dpy, m->barwin, ShapeBounding, 0, 0, &panel, 1, ShapeSet, Unsorted);
  drawpanel(panel.x, panel.y, panel.width, panel.height);

  dc.x = panel.x + 2;
  dc.y = panel.y + 2;
  for(i = 0, w = 0; i < LENGTH(tags); i++)
    w += TEXTW(tags[i]);
  drawwell(dc.x, dc.y, w, dc.h, dc.well[ColBG]);
  for(i = 0; i < LENGTH(tags); i++) {
    dc.w = TEXTW(tags[i]);
    col = m->tagset[m->seltags] & 1 << i ? dc.sel : dc.well;
    drawtext(tags[i], col, urg & 1 << i, col == dc.sel || urg & 1 << i);
    // in the well tags have no bevel: the square starts at the tag's edge,
    // except on the first tag where the well's own edge is
    x = (i > 0 && col == dc.well && !(urg & 1 << i));
    dc.x -= x;
    drawsquare(((m == selmon && selmon->sel && selmon->sel->tags & 1 << i) ||
                (occ & 1<<i && m->tagset[m->seltags] & 1 << i)),
               occ & 1 << i, urg & 1 << i, col);
    dc.x += x;
   // // orange line under number
   // if (m->tagset[m->seltags] & 1 << i) {
   //   XSetForeground(dpy, dc.gc, col[ColBorder]);
   //   int h = dc.font.ascent + dc.font.descent;
   //   XFillRectangle(dpy, dc.drawable, dc.gc, dc.x, dc.y+h, dc.w, 2);
   // }

    dc.x += dc.w;
  }
  //dc.x += 1;
  //drawgroove(dc.x, panel.y + 1, panel.height - 2);
  dc.x += 3;
  dc.w = blw = TEXTW(m->ltsymbol);
  drawtext(m->ltsymbol, dc.sel, False, False);
  dc.x += dc.w;
  drawgroove(dc.x, panel.y + 1, panel.height - 2);
  dc.x += 3;
  x = dc.x;
  /* status is drawn on all monitors */
  dc.w = TEXTW(stext);
  dc.x = panel.x + panel.width - 2 - dc.w;
  if(dc.x < x) {
    dc.x = x;
    dc.w = panel.x + panel.width - 2 - x;
  }
  drawwell(dc.x, dc.y, dc.w, dc.h, dc.well[ColBG]);
  drawtext(stext, dc.well, False, False);
  //drawgroove(dc.x - 1 - 3, panel.y + 1, panel.height - 2);
  // // Line under status
  // XSetForeground(dpy, dc.gc, dc.sel[ColBorder]);
  // int h1 = dc.font.ascent + dc.font.descent;
  // XFillRectangle(dpy, dc.drawable, dc.gc, dc.x, dc.y+h1+1, dc.w, 1);

  // monocle with 2+ windows: one tab per window between the separators, otherwise empty
  m->tabw = 0;
  for(n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
  if((m->lt[m->sellt]->arrange == monocle || m->lt[m->sellt]->arrange == scroller)
     && n > 1 && (w = dc.x - 1 - x) > n * dc.h) {
    m->tabx = x;
    m->tabw = w;
    for(t = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), t++) {
      dc.x = x + t * w / n;
      dc.w = x + (t + 1) * w / n - dc.x - (t < n - 1 ? 3 : 0);
      if(c == m->sel)
        drawwell(dc.x, dc.y, dc.w, dc.h, dc.sel[ColBG]);
      drawtext(c->name, dc.sel, False, False);
      if(t < n - 1)
        drawgroove(dc.x + dc.w, panel.y + 1, panel.height - 2);
    }
  }
  XCopyArea(dpy, dc.drawable, m->barwin, dc.gc, 0, 0, m->ww_org, bh, 0, 0);
  XSync(dpy, False);
}

void drawbars(void) {
  Monitor *m;

  for(m = mons; m; m = m->next)
    drawbar(m);
}

// 64x64 tile on top of the dock while the bar is hidden: tags in a 3x3 well, mode below
void drawpager(Monitor *m, unsigned int occ, unsigned int urg) {
  int i, cx, cy, y;
  unsigned long *col, face;
  Drawable bar = dc.drawable;
  Pixmap pm = XCreatePixmap(dpy, root, 64, 64, DefaultDepth(dpy, screen));

  drawbeveledbackground(pm, 0, 0, 64, 64, False);
  dc.drawable = pm;
  drawwell(4, 4, 3*PAGERCW + 2, 3*PAGERCH + 2, dc.well[ColBG]);
  for(i = 0; i < LENGTH(tags) && i < 9; i++) {
    cx = 5 + (i % 3) * PAGERCW;
    cy = 5 + (i / 3) * PAGERCH;
    col = m->tagset[m->seltags] & 1 << i ? dc.sel : dc.well;
    if(col == dc.sel || urg & 1 << i) {
      // raised key, like the selected tag in the bar
      face = col[urg & 1 << i ? ColFG : ColBG];
      XSetForeground(dpy, dc.gc, face);
      XFillRectangle(dpy, dc.drawable, dc.gc, cx, cy, PAGERCW, PAGERCH);
      XSetForeground(dpy, dc.gc, multiplycolor(face, 1.55));
      XFillRectangle(dpy, dc.drawable, dc.gc, cx, cy, PAGERCW, 1);
      XFillRectangle(dpy, dc.drawable, dc.gc, cx, cy, 1, PAGERCH);
      XSetForeground(dpy, dc.gc, multiplycolor(face, 0.5));
      XFillRectangle(dpy, dc.drawable, dc.gc, cx+1, cy+PAGERCH-1, PAGERCW-1, 1);
      XFillRectangle(dpy, dc.drawable, dc.gc, cx+PAGERCW-1, cy, 1, PAGERCH);
      dc.x = cx;
      dc.y = cy;
    } else {
      // no bevel in the well: the square sits on the cell's corner
      dc.x = cx - 1;
      dc.y = cy - 1;
    }
    drawcentered(tags[i], cx, cy, PAGERCW, PAGERCH, col[urg & 1 << i ? ColBG : ColFG]);
    drawsquare(((m == selmon && selmon->sel && selmon->sel->tags & 1 << i) ||
                (occ & 1<<i && m->tagset[m->seltags] & 1 << i)),
               occ & 1 << i, urg & 1 << i, col);
  }
  // horizontal version of the bar's separator, mode underneath
  y = 4 + 3*PAGERCH + 2 + 2;
  XSetForeground(dpy, dc.gc, multiplycolor(dc.sel[ColBG], 0.5));
  XFillRectangle(dpy, dc.drawable, dc.gc, 1, y, 62, 1);
  XSetForeground(dpy, dc.gc, dc.norm[ColBorder]);
  XFillRectangle(dpy, dc.drawable, dc.gc, 1, y+1, 62, 1);
  XSetForeground(dpy, dc.gc, multiplycolor(dc.sel[ColBG], 1.55));
  XFillRectangle(dpy, dc.drawable, dc.gc, 1, y+2, 62, 1);
  drawcentered(m->ltsymbol, 3, y + 3, 58, 61 - (y + 3), dc.sel[ColFG]);
  dc.drawable = bar;

  XMoveWindow(dpy, m->pagerwin, m->mx + m->mw - 64, m->my);
  XMapWindow(dpy, m->pagerwin);
  XSetWindowBackgroundPixmap(dpy, m->pagerwin, pm);
  XClearWindow(dpy, m->pagerwin);
  XFreePixmap(dpy, pm);
}

void drawcentered(const char *text, int x, int y, int w, int h, unsigned long color) {
  int len = strlen(text);

  XSetForeground(dpy, dc.gc, color);
  x += (w - textnw(text, len)) / 2;
  y += h / 2 - (dc.font.ascent + dc.font.descent) / 2 + dc.font.ascent;
  if(dc.font.set)
    XmbDrawString(dpy, dc.drawable, dc.font.set, dc.gc, x, y, text, len);
  else
    XDrawString(dpy, dc.drawable, dc.gc, x, y, text, len);
}

void drawsquare(Bool filled, Bool empty, Bool invert, unsigned long col[ColLast]) {
  int x;

  XSetForeground(dpy, dc.gc, col[invert ? ColBG : ColFG]);
  x = 3; // 4x4 square, independent of font and bar padding
  if(filled) {
    // XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1, dc.y+1, x+1, x+1);
    XSetForeground(dpy, dc.gc, multiplycolor(col[invert ? ColFG : ColBG], 1.55));
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+2, dc.y+1+x, x, 1);
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1+x, dc.y+2, 1, x);
    XSetForeground(dpy, dc.gc, multiplycolor(col[invert ? ColFG : ColBG], 0.5));
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1, dc.y+1, x+1, 1);
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1, dc.y+1, 1, x+1);
  } else if(empty && col == dc.well && !invert) {
    // raised slate square on the cream well, like the float mark
    XSetForeground(dpy, dc.gc, dc.sel[ColBG]);
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1, dc.y+1, x+1, x+1);
    XSetForeground(dpy, dc.gc, multiplycolor(dc.sel[ColBG], 1.55));
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1, dc.y+1, x+1, 1);
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1, dc.y+1, 1, x+1);
    XSetForeground(dpy, dc.gc, multiplycolor(dc.sel[ColBG], 0.5));
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1, dc.y+1+x, x+1, 1);
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1+x, dc.y+1, 1, x+1);
  } else if(empty) {
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1, dc.y+1, x+1, 1);
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1, dc.y+1+x, x+1, 1);
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1, dc.y+1, 1, x+1);
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x+1+x, dc.y+1, 1, x+1);
  }
}

// vertical separator, same as the title bar ones: shadow | black | highlight
void drawgroove(int x, int y, int h) {
  XSetForeground(dpy, dc.gc, multiplycolor(dc.sel[ColBG], 0.5));
  XFillRectangle(dpy, dc.drawable, dc.gc, x, y, 1, h);
  XSetForeground(dpy, dc.gc, dc.norm[ColBorder]);
  XFillRectangle(dpy, dc.drawable, dc.gc, x+1, y, 1, h);
  XSetForeground(dpy, dc.gc, multiplycolor(dc.sel[ColBG], 1.55));
  XFillRectangle(dpy, dc.drawable, dc.gc, x+2, y, 1, h);
}

// 1px edges as fills: dc.gc has line width 1, which drops a line's last pixel
void drawpanel(int x, int y, int w, int h) {
  // black outline + 1px bevel, like the window title bars
  XSetForeground(dpy, dc.gc, dc.norm[ColBorder]);
  XFillRectangle(dpy, dc.drawable, dc.gc, x, y, w, h);
  XSetForeground(dpy, dc.gc, dc.sel[ColBG]);
  XFillRectangle(dpy, dc.drawable, dc.gc, x+1, y+1, w-2, h-2);
  XSetForeground(dpy, dc.gc, multiplycolor(dc.sel[ColBG], 1.55));
  XFillRectangle(dpy, dc.drawable, dc.gc, x+1, y+1, w-2, 1);
  XFillRectangle(dpy, dc.drawable, dc.gc, x+1, y+1, 1, h-2);
  XSetForeground(dpy, dc.gc, multiplycolor(dc.sel[ColBG], 0.5));
  XFillRectangle(dpy, dc.drawable, dc.gc, x+2, y+h-2, w-3, 1);
  XFillRectangle(dpy, dc.drawable, dc.gc, x+w-2, y+1, 1, h-2);
}

void drawwell(int x, int y, int w, int h, unsigned long color) {
  XSetForeground(dpy, dc.gc, color);
  XFillRectangle(dpy, dc.drawable, dc.gc, x, y, w, h);
  // edges come from the panel the well is cut into, not from the fill
  XSetForeground(dpy, dc.gc, multiplycolor(dc.sel[ColBG], 0.5));
  XFillRectangle(dpy, dc.drawable, dc.gc, x, y, w, 1);
  XFillRectangle(dpy, dc.drawable, dc.gc, x, y, 1, h);
  XSetForeground(dpy, dc.gc, multiplycolor(dc.sel[ColBG], 1.55));
  XFillRectangle(dpy, dc.drawable, dc.gc, x+1, y+h-1, w-1, 1);
  XFillRectangle(dpy, dc.drawable, dc.gc, x+w-1, y+1, 1, h-1);
}

void drawtext(const char *text, unsigned long col[ColLast], Bool invert, Bool box) {
  char buf[256];
  int i, x, y, h, len, olen;
  unsigned long color = col[invert ? ColFG : ColBG];

  if(box) {
    XSetForeground(dpy, dc.gc, color);
    XFillRectangle(dpy, dc.drawable, dc.gc, dc.x, dc.y, dc.w, dc.h);
    XSetForeground(dpy, dc.gc, multiplycolor(color, col != dc.sel ? 1 : 1.55));
    XDrawRectangle(dpy, dc.drawable, dc.gc, dc.x, dc.y, dc.w-1, dc.h-1);
    XSetForeground(dpy, dc.gc, multiplycolor(color, col != dc.sel ? 1 : 0.5));
    XDrawLine(dpy, dc.drawable, dc.gc, dc.x, dc.y+dc.h-1, dc.x+dc.w, dc.y+dc.h-1);
    XDrawLine(dpy, dc.drawable, dc.gc, dc.x+dc.w-1, dc.y+dc.h-1, dc.x+dc.w-1, dc.y);
  }

  if(!text)
    return;
  olen = strlen(text);
  h = dc.font.ascent + dc.font.descent;
  y = dc.y + (dc.h / 2) - (h / 2) + dc.font.ascent;
  x = dc.x + (h / 2);
  /* shorten text if necessary */
  for(len = MIN(olen, sizeof buf); len && textnw(text, len) > dc.w - h; len--);
  if(!len)
    return;
  memcpy(buf, text, len);
  if(len < olen)
    for(i = len; i && i > len - 3; buf[--i] = '.');
  XSetForeground(dpy, dc.gc, col[invert ? ColBG : ColFG]);
  if(dc.font.set)
    XmbDrawString(dpy, dc.drawable, dc.font.set, dc.gc, x, y, buf, len);
  else
    XDrawString(dpy, dc.drawable, dc.gc, x, y, buf, len);
}

void enternotify(XEvent *e) {
  Client *c;
  Monitor *m;
  XCrossingEvent *ev = &e->xcrossing;

  if((ev->mode != NotifyNormal || ev->detail == NotifyInferior) && ev->window != root)
    return;
  c = wintoclient(ev->window);
  m = c ? c->mon : wintomon(ev->window);
  if(m != selmon) {
    unfocus(selmon->sel, True);
    selmon = m;
  }
  else if(!c || c == selmon->sel) {
    goto cursor;
  }
  focus(c);

cursor:
  if(closepressedclient)
    return;
  if(c && overtitleregion(c, ev->x, ev->y))
    grabbarcursor(c);
  else
    ungrabbarcursor();
}

void expose(XEvent *e) {
  Monitor *m;
  XExposeEvent *ev = &e->xexpose;
  Client *c;

  if(ev->count == 0 && (m = wintomon(ev->window)))
    drawbar(m);

  // Handle expose events for dockapp parent windows
  if((c = wintoclient(ev->window)) && c->isdock) {
    if(ev->window == c->win)
      drawdockbg(c->win);
  }

  // Handle expose events for minimized tile windows
  if((c = wintoclient(ev->window)) && c->minwin == ev->window) {
    drawminimizedtile(c);
  }
}

void focus(Client *c) {
  XRectangle r;

  if(!c || !ISVISIBLE(c)) {
    for(c = selmon->stack; c && (!ISVISIBLE(c) || c->isdock); c = c->snext);
    if(c && c->isdock)
      c = NULL;
  }
  if(selmon->sel && selmon->sel != c)
    unfocus(selmon->sel, False);
  if(c) {
    if(c->mon != selmon)
      selmon = c->mon;
    if(c->isurgent)
      clearurgent(c);
    if(!c->isdock) {
      grabbuttons(c, True);
      detachstack(c);
      attachstack(c);
      setborder(c, StateFocused);
      setfocus(c);
    }
    else
      XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
  }
  else
    XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
  selmon->sel = c;
  if(c && (shaperect(c, &r), r.width != c->w + 2)) // scroller: a cut column scrolls into view
    arrangemon(c->mon);
  drawbars();
}

void focusin(XEvent *e) { /* there are some broken focus acquiring clients */
  XFocusChangeEvent *ev = &e->xfocus;

  if(selmon->sel && ev->window != selmon->sel->win)
    setfocus(selmon->sel);
}

void focusmon(const Arg *arg) {
  Monitor *m;

  if(!mons->next)
    return;
  if((m = dirtomon(arg->i)) == selmon)
    return;
  unfocus(selmon->sel, True);
  selmon = m;
  focus(NULL);
}

void focusstack(const Arg *arg) {
  Client *c = NULL, *i;

  if(!selmon->sel)
    return;
  if(arg->i > 0) {
    for(c = selmon->sel->next; c && !ISVISIBLE(c); c = c->next);
    if(!c)
      for(c = selmon->clients; c && !ISVISIBLE(c); c = c->next);
  }
  else {
    for(i = selmon->clients; i != selmon->sel; i = i->next)
      if(ISVISIBLE(i))
        c = i;
    if(!c)
      for(; i; i = i->next)
        if(ISVISIBLE(i))
          c = i;
  }
  if(c) {
    focus(c);
    if(selmon->lt[selmon->sellt]->arrange == scroller)
      arrangemon(selmon);
    else
      restack(selmon);
  }
}

Atom getatomprop(Client *c, Atom prop) {
  int di;
  unsigned long dl;
  unsigned char *p = NULL;
  Atom da, atom = None;

  if(XGetWindowProperty(dpy, c->win, prop, 0L, sizeof atom, False, XA_ATOM,
                        &da, &di, &dl, &dl, &p) == Success && p) {
    atom = *(Atom *)p;
    XFree(p);
  }
  return atom;
}

unsigned long getcolor(const char *colstr) {
  Colormap cmap = DefaultColormap(dpy, screen);
  XColor color;

  if(!XAllocNamedColor(dpy, cmap, colstr, &color, &color))
    die("error, cannot allocate color '%s'\n", colstr);
  color.pixel |= 0xff << 24; /* fix transparent borders */
  return color.pixel;
}

Bool getrootptr(int *x, int *y) {
  int di;
  unsigned int dui;
  Window dummy;

  return XQueryPointer(dpy, root, &dummy, &dummy, x, y, &di, &di, &dui);
}

long getstate(Window w) {
  int format;
  long result = -1;
  unsigned char *p = NULL;
  unsigned long n, extra;
  Atom real;

  if(XGetWindowProperty(dpy, w, wmatom[WMState], 0L, 2L, False, wmatom[WMState],
                        &real, &format, &n, &extra, (unsigned char **)&p) != Success)
    return -1;
  if(n != 0)
    result = *p;
  XFree(p);
  return result;
}

Bool gettextprop(Window w, Atom atom, char *text, unsigned int size) {
  char **list = NULL;
  int n;
  XTextProperty name;

  if(!text || size == 0)
    return False;
  text[0] = '\0';
  XGetTextProperty(dpy, w, &name, atom);
  if(!name.nitems)
    return False;
  if(name.encoding == XA_STRING)
    strncpy(text, (char *)name.value, size - 1);
  else {
    if(XmbTextPropertyToTextList(dpy, &name, &list, &n) >= Success && n > 0 && *list) {
      strncpy(text, *list, size - 1);
      XFreeStringList(list);
    }
  }
  text[size - 1] = '\0';
  XFree(name.value);
  return True;
}

void grabbuttons(Client *c, Bool focused) {
  updatenumlockmask();
  {
    unsigned int i, j;
    unsigned int modifiers[] = { 0, LockMask, numlockmask, numlockmask|LockMask };
    XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
    if(focused) {
      for(i = 0; i < LENGTH(buttons); i++)
        if(buttons[i].click == ClkClientWin)
          for(j = 0; j < LENGTH(modifiers); j++)
            XGrabButton(dpy, buttons[i].button,
                        buttons[i].mask | modifiers[j],
                        c->win, False, BUTTONMASK,
                        GrabModeAsync, GrabModeSync, None, None);
      for(j = 0; j < LENGTH(modifiers); j++)
        XGrabButton(dpy, Button1, modifiers[j], c->win, False,
                    BUTTONMASK, GrabModeSync, GrabModeAsync, None, None);
    }
    else
      XGrabButton(dpy, AnyButton, AnyModifier, c->win, False,
                  BUTTONMASK, GrabModeAsync, GrabModeSync, None, None);
  }
}

void grabkeys(void) {
  updatenumlockmask();
  {
    unsigned int i, j;
    unsigned int modifiers[] = { 0, LockMask, numlockmask, numlockmask|LockMask };
    KeyCode code;

    XUngrabKey(dpy, AnyKey, AnyModifier, root);
    for(i = 0; i < LENGTH(keys); i++)
      if((code = XKeysymToKeycode(dpy, keys[i].keysym)))
        for(j = 0; j < LENGTH(modifiers); j++)
          XGrabKey(dpy, code, keys[i].mod | modifiers[j], root,
                   True, GrabModeAsync, GrabModeAsync);
  }
}

void incnmaster(const Arg *arg) {
  selmon->nmaster = selmon->pertag->nmasters[selmon->pertag->curtag] = MAX(selmon->nmaster + arg->i, 0);
  arrange(selmon);
}

void initfont(const char *fontstr) {
  char *def, **missing;
  int n;

  dc.font.set = XCreateFontSet(dpy, fontstr, &missing, &n, &def);
  if(missing) {
    while(n--)
      fprintf(stderr, "dwm: missing fontset: %s\n", missing[n]);
    XFreeStringList(missing);
  }
  if(dc.font.set) {
    XFontStruct **xfonts;
    char **font_names;

    dc.font.ascent = dc.font.descent = 0;
    XExtentsOfFontSet(dc.font.set);
    n = XFontsOfFontSet(dc.font.set, &xfonts, &font_names);
    while(n--) {
      dc.font.ascent = MAX(dc.font.ascent, (*xfonts)->ascent);
      dc.font.descent = MAX(dc.font.descent,(*xfonts)->descent);
      xfonts++;
    }
  }
  else {
    if(!(dc.font.xfont = XLoadQueryFont(dpy, fontstr))
       && !(dc.font.xfont = XLoadQueryFont(dpy, "fixed")))
      die("error, cannot load font: '%s'\n", fontstr);
    dc.font.ascent = dc.font.xfont->ascent;
    dc.font.descent = dc.font.xfont->descent;
  }
  dc.font.height = dc.font.ascent + dc.font.descent;
}

#ifdef XINERAMA
static Bool isuniquegeom(XineramaScreenInfo *unique, size_t n, XineramaScreenInfo *info) {
  while(n--)
    if(unique[n].x_org == info->x_org && unique[n].y_org == info->y_org
       && unique[n].width == info->width && unique[n].height == info->height)
      return False;
  return True;
}
#endif /* XINERAMA */

void keypress(XEvent *e) {
  unsigned int i;
  KeySym keysym;
  XKeyEvent *ev;

  ev = &e->xkey;
  keysym = XkbKeycodeToKeysym(dpy, (KeyCode)ev->keycode, 0, 0);
  for(i = 0; i < LENGTH(keys); i++)
    if(keysym == keys[i].keysym
       && CLEANMASK(keys[i].mod) == CLEANMASK(ev->state)
       && keys[i].func)
      keys[i].func(&(keys[i].arg));
}

void grabbarcursor(Client *c) {
  if(!c)
    return;
  if(barcursorgrabbed && barcursorclient == c)
    return;
  ungrabbarcursor();
  if(XGrabPointer(dpy, c->win, False,
                  ButtonPressMask|ButtonReleaseMask|PointerMotionMask|EnterWindowMask|LeaveWindowMask,
                  GrabModeAsync, GrabModeAsync, None, cursor[CurNormal],
                  CurrentTime) == GrabSuccess) {
    barcursorgrabbed = True;
    barcursorclient = c;
  }
}

void leavenotify(XEvent *e) {
  (void)e;
  if(closepressedclient || minimizepressedclient)
    return;
  ungrabbarcursor();
}

void ungrabbarcursor(void) {
  if(!barcursorgrabbed)
    return;
  XUngrabPointer(dpy, CurrentTime);
  barcursorgrabbed = False;
  barcursorclient = NULL;
}

void killclient(const Arg *arg) {
  if(!selmon->sel)
    return;
  if(selmon->sel->isdock) {
    if(!sendevent(selmon->sel, wmatom[WMDelete])) {
      XGrabServer(dpy);
      XSetErrorHandler(xerrordummy);
      XDestroyWindow(dpy, selmon->sel->win);
      XSync(dpy, False);
      XSetErrorHandler(xerror);
      XUngrabServer(dpy);
    }
  }
  else if(!sendevent(selmon->sel, wmatom[WMDelete])) {
    XGrabServer(dpy);
    XSetErrorHandler(xerrordummy);
    XSetCloseDownMode(dpy, DestroyAll);
    XKillClient(dpy, selmon->sel->win);
    XSync(dpy, False);
    XSetErrorHandler(xerror);
    XUngrabServer(dpy);
  }
}

Bool overclosebutton(Client *c, int x, int y) {
  int cb_w, cb_x, cb_y;

  if(!c)
    return False;
  cb_w = titlepx + 3;
  cb_x = c->w - cb_w;
  cb_y = -c->bw + 1;
  return y < 0 && x >= cb_x && x < cb_x + cb_w && y >= cb_y && y < cb_y + titlepx;
}

Bool overminimizebutton(Client *c, int x, int y) {
  int icon_w, icon_x, icon_y;

  if(!c)
    return False;
  icon_w = titlepx;
  icon_x = 0;
  icon_y = -c->bw + 1;
  return y < 0 && x >= icon_x && x < icon_x + icon_w && y >= icon_y && y < icon_y + icon_w;
}

Bool overbottomright(Client *c, int x, int y) {
  if(!c)
    return False;
  int br_y = c->h + 1;
  int br_x = c->w - 25;
  return y >= br_y && y < br_y + bottompx && x >= br_x && x < c->w;
}

Bool overtitleregion(Client *c, int x, int y) {
  int title_y;

  if(!c)
    return False;
  title_y = -c->bw + 1;
  return y < 0 && x >= 0 && x < c->w && y >= title_y && y < title_y + titlepx;
}

void manage(Window w, XWindowAttributes *wa) {
  Client *c, *t = NULL;
  Monitor *m;
  Window trans = None;
  XWindowChanges wc;
  Atom da; int di; unsigned long n, dl; long *p = NULL; // restore from persist()

  if(!(c = calloc(1, sizeof(Client))))
    die("fatal: could not malloc() %u bytes\n", sizeof(Client));
  c->win = w;
  c->mon = selmon;

  /* geometry */
  c->x = c->oldx = wa->x;
  c->y = c->oldy = wa->y;
  c->w = c->oldw = wa->width;
  c->h = c->oldh = wa->height;
  c->oldbw = wa->border_width;

  c->isdock = isdockapp(c);
  c->dockmain = None;
  c->dockicon = None;
  c->minwin = None;

  if(c->isdock) {
    c->bw = 0;
    c->tags = ~0;
    c->isfloating = True;

    updatetitle(c);
    updatesizehints(c);
    updatewmhints(c);

    // Check for icon_window before overwriting c->win
    XWMHints *wmhints = XGetWMHints(dpy, c->win);
    if(wmhints && (wmhints->flags & IconWindowHint) && wmhints->icon_window != None) {
      c->dockmain = c->win;
      c->dockicon = wmhints->icon_window;
    } else {
      c->dockmain = c->win;
      c->dockicon = c->win;
    }
    if(wmhints) XFree(wmhints);

    setclientstate(c, IconicState); // on dockmain: scan() adopts it again after a restart
    c->win = createdockparent(c);

    // Center dockapp if its actual size is smaller than 64x64
    unsigned int w, h, bw, depth;
    int gx, gy;
    Window root_ret;

    if(XGetGeometry(dpy, c->dockicon, &root_ret, &gx, &gy, &w, &h, &bw, &depth)) {
      if(w < 64 || h < 64) {
        int center_x = (64 - w) / 2;
        int center_y = (64 - h) / 2;
        XMoveWindow(dpy, c->dockicon, center_x, center_y);
      }
    }

    attachdock(c);
    updatedockpos(c->mon);
    arrange(c->mon);
    arrangedock(c->mon);
    drawbars();
    return;
  }

  updatetitle(c);
  if(XGetTransientForHint(dpy, w, &trans) && (t = wintoclient(trans))) {
    c->mon = t->mon;
    c->tags = t->tags;
  }
  else {
    applyrules(c);
  }
  if(XGetWindowProperty(dpy, w, wmatom[WMClient], 0, 7, False, XA_CARDINAL, &da, &di, &n, &dl,
                        (unsigned char **)&p) == Success && p && n == 7) { // saved by persist() before a restart
    c->tags = p[0];
    for(m = mons; m; m = m->next)
      if(m->num == p[1])
        c->mon = m;
    if((c->isfloating = p[2])) {
      c->x = p[3]; c->y = p[4]; c->w = p[5]; c->h = p[6];
    }
  }
  if(p) XFree(p);

  if(c->x + WIDTH(c) > c->mon->mx + c->mon->mw)
    c->x = c->mon->mx + c->mon->mw - WIDTH(c);
  if(c->y + HEIGHT(c) > c->mon->my + c->mon->mh)
    c->y = c->mon->my + c->mon->mh - HEIGHT(c);
  c->x = MAX(c->x, c->mon->mx);
  c->y = MAX(c->y, ((c->mon->by == c->mon->my) && (c->x + (c->w / 2) >= c->mon->wx)
                    && (c->x + (c->w / 2) < c->mon->wx + c->mon->ww)) ? bh : c->mon->my);
  c->bw = borderpx;

  if (c->tags != scratchtag && !strcmp(c->name, scratchpadname)) { // not when restored
    c->mon->tagset[c->mon->seltags] |= c->tags = scratchtag;
    c->isfloating = True;
    c->x = c->mon->wx + (c->mon->ww / 2 - WIDTH(c) / 2);
    c->y = c->mon->wy + (c->mon->wh / 2 - HEIGHT(c) / 2);
  }

  wc.border_width = c->bw;
  XConfigureWindow(dpy, w, CWBorderWidth, &wc);
  configure(c);
  updatewindowtype(c);
  updatesizehints(c);
  updatewmhints(c);
  XSelectInput(dpy, w, EnterWindowMask|LeaveWindowMask|PointerMotionMask
               |FocusChangeMask|PropertyChangeMask|StructureNotifyMask);
  if(shape_event_base >= 0)
    XShapeSelectInput(dpy, w, ShapeNotifyMask);
  grabbuttons(c, False);
  if(!c->isfloating)
    c->isfloating = c->oldstate = trans != None || c->isfixed;
  if(c->isfloating)
    XRaiseWindow(dpy, c->win);
  attach(c);
  attachstack(c);
  XMoveResizeWindow(dpy, c->win, c->x + 2 * sw, c->y, c->w, c->h);
  setclientstate(c, NormalState);
  if (c->mon == selmon)
    unfocus(selmon->sel, False);
  c->mon->sel = c;
  arrange(c->mon);
  XMapWindow(dpy, c->win);
  focus(NULL);
  if(!c->tags) { c->tags = 1; minimize(c); } // restored minimized, minimize() wants it visible first
}

void mappingnotify(XEvent *e) {
  XMappingEvent *ev = &e->xmapping;

  XRefreshKeyboardMapping(ev);
  if(ev->request == MappingKeyboard)
    grabkeys();
}

void maprequest(XEvent *e) {
  static XWindowAttributes wa;
  XMapRequestEvent *ev = &e->xmaprequest;

  if(!XGetWindowAttributes(dpy, ev->window, &wa))
    return;
  if(wa.override_redirect)
    return;
  if(!wintoclient(ev->window))
    manage(ev->window, &wa);
}

void monocle(Monitor *m) {
  unsigned int n = 0;
  Client *c;

  for(c = m->clients; c; c = c->next)
    if(ISVISIBLE(c))
      n++;
  if(n > 0) /* override layout symbol */
    snprintf(m->ltsymbol, sizeof m->ltsymbol, "[%d]", n);
  for(c = nexttiled(m->clients); c; c = nexttiled(c->next))
    resize(c, m->wx - (c->bw-1), m->wy, m->ww - 2, m->wh - c->bw - (bottompx+2), False);
}

void motionnotify(XEvent *e) {
  static Monitor *mon = NULL;
  Monitor *m;
  Client *c;
  XMotionEvent *ev = &e->xmotion;

  if(ev->window == root) {
    if((m = recttomon(ev->x_root, ev->y_root, 1, 1)) != mon && mon) {
      selmon = m;
      focus(NULL);
    }
    mon = m;
  }
  else if((c = wintoclient(ev->window)) && overtitleregion(c, ev->x, ev->y)) {
    grabbarcursor(c);
    return;
  }
  else if((c = wintoclient(ev->window)) && overbottomright(c, ev->x, ev->y)) {
    grabbarcursor(c);
    return;
  }
  if(closepressedclient || minimizepressedclient)
    return;
  ungrabbarcursor();
}

void moveresize(const Arg *arg) {
  XEvent ev;
  Monitor *m = selmon;

  if(!(m->sel && arg && arg->v) || m->sel->isdock)
    return;
  if(m->lt[m->sellt]->arrange && !m->sel->isfloating)
    togglefloating(NULL);

  resize(m->sel, m->sel->x + ((int *)arg->v)[0],
         m->sel->y + ((int *)arg->v)[1],
         m->sel->w + ((int *)arg->v)[2],
         m->sel->h + ((int *)arg->v)[3],
         True);

  while(XCheckMaskEvent(dpy, EnterWindowMask, &ev));
}

void movemouse(const Arg *arg) {
  int x, y, ocx, ocy, nx, ny;
  Client *c;
  Monitor *m;
  XEvent ev;

  if(!(c = selmon->sel) || c->isdock)
    return;
  restack(selmon);
  ocx = c->x;
  ocy = c->y;
  if(XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
                  None, cursor[CurMove], CurrentTime) != GrabSuccess)
    return;
  if(!getrootptr(&x, &y))
    return;
  do {
    XMaskEvent(dpy, MOUSEMASK|ExposureMask|SubstructureRedirectMask, &ev);
    switch(ev.type) {
    case ConfigureRequest:
    case Expose:
    case MapRequest:
      handler[ev.type](&ev);
      break;
    case MotionNotify:
      nx = ocx + (ev.xmotion.x - x);
      ny = ocy + (ev.xmotion.y - y);
      if(nx >= selmon->wx && nx <= selmon->wx + selmon->ww
         && ny >= selmon->wy && ny <= selmon->wy + selmon->wh) {
        if(abs(selmon->wx - nx) < snap)
          nx = selmon->wx;
        else if(abs((selmon->wx + selmon->ww) - (nx + WIDTH(c))) < snap)
          nx = selmon->wx + selmon->ww - WIDTH(c);
        if(abs(selmon->wy - ny) < snap)
          ny = selmon->wy;
        else if(abs((selmon->wy + selmon->wh) - (ny + HEIGHT(c))) < snap)
          ny = selmon->wy + selmon->wh - HEIGHT(c);
        if(!c->isfloating && selmon->lt[selmon->sellt]->arrange
           && (abs(nx - c->x) > snap || abs(ny - c->y) > snap))
          togglefloating(NULL);
      }
      if(!selmon->lt[selmon->sellt]->arrange || c->isfloating)
        resize(c, nx, ny, c->w, c->h, True);
      break;
    }
  } while(ev.type != ButtonRelease);
  XUngrabPointer(dpy, CurrentTime);
  if((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
    sendmon(c, m);
    selmon = m;
    focus(NULL);
  }
}

Client *nexttiled(Client *c) {
  for(; c && (c->isfloating || !ISVISIBLE(c) || c->isdock); c = c->next);
  return c;
}

void pop(Client *c) {
  if(c->isdock)
    return;
  detach(c);
  attach(c);
  focus(c);
  arrange(c->mon);
}

void propertynotify(XEvent *e) {
  Client *c;
  Window trans;
  XPropertyEvent *ev = &e->xproperty;

  if((ev->window == root) && (ev->atom == XA_WM_NAME))
    updatestatus();
  else if(ev->state == PropertyDelete)
    return; /* ignore */
  else if((c = wintoclient(ev->window))) {
    switch(ev->atom) {
    default: break;
    case XA_WM_TRANSIENT_FOR:
      if(!c->isfloating && (XGetTransientForHint(dpy, c->win, &trans)) &&
         (c->isfloating = (wintoclient(trans)) != NULL))
        arrange(c->mon);
      break;
    case XA_WM_NORMAL_HINTS:
      updatesizehints(c);
      break;
    case XA_WM_HINTS:
      updatewmhints(c);
      drawbars();
      break;
    }
    if(ev->atom == XA_WM_NAME || ev->atom == netatom[NetWMName]) {
      updatetitle(c);
      setborder(c, STATEAUTO(c));
      drawbar(c->mon); // monocle tabs show every window's title
      if(c->tags == 0 && c->minwin != None)
        drawminimizedtile(c);
    }
    if(ev->atom == netatom[NetWMWindowType])
      updatewindowtype(c);
    if(ev->atom == netatom[NetWMIcon]) {
      if(c->tags == 0 && c->minwin != None)
        drawminimizedtile(c);
    }
  }
}

Bool bordershapematches(Client *c) {
  Bool bounding_shaped, clip_shaped;
  int x_bounding, y_bounding, x_clip, y_clip;
  unsigned int w_bounding, h_bounding, w_clip, h_clip;
  int default_x, default_y, default_w, default_h;
  int shape_x, shape_y, shape_w, shape_h;
  int want_x1, want_y1, want_x2, want_y2;
  XRectangle r;

  if(shape_event_base < 0 || !c || c->isdock || c->w <= 0 || c->h <= 0)
    return True;

  if(!XShapeQueryExtents(dpy, c->win,
                         &bounding_shaped, &x_bounding, &y_bounding, &w_bounding, &h_bounding,
                         &clip_shaped, &x_clip, &y_clip, &w_clip, &h_clip))
    return True;

  default_x = -c->bw;
  default_y = -c->bw;
  default_w = c->w + 2 * c->bw;
  default_h = c->h + 2 * c->bw;

  shaperect(c, &r);
  shape_x = r.x; shape_y = r.y; shape_w = r.width; shape_h = r.height;

  want_x1 = MAX(default_x, shape_x);
  want_y1 = MAX(default_y, shape_y);
  want_x2 = MIN(default_x + default_w, shape_x + shape_w);
  want_y2 = MIN(default_y + default_h, shape_y + shape_h);

  if(want_x2 <= want_x1 || want_y2 <= want_y1)
    return !bounding_shaped;

  return bounding_shaped
      && x_bounding == want_x1
      && y_bounding == want_y1
      && w_bounding == (unsigned int)(want_x2 - want_x1)
      && h_bounding == (unsigned int)(want_y2 - want_y1);
}

void shapenotify(XEvent *e) {
  XShapeEvent *ev = (XShapeEvent *)e;
  Client *c;

  if(ev->kind != ShapeBounding)
    return;

  if(!(c = wintoclient(ev->window)) || c->isdock)
    return;

  /* Chromium / Electron occasionally rewrites ShapeBounding on X11.
   * Reapply only our mask here, not the full border pixmap, to minimize
   * how long the temporary wrong shape stays visible. */
  if(!bordershapematches(c)) {
    setshape(c);
    XSync(dpy, False);
  }
}

void quit(const Arg *arg) {
  running = False;
}

Monitor *recttomon(int x, int y, int w, int h) {
  Monitor *m, *r = selmon;
  int a, area = 0;

  for(m = mons; m; m = m->next)
    if((a = INTERSECT(x, y, w, h, m)) > area) {
      area = a;
      r = m;
    }
  return r;
}

void resize(Client *c, int x, int y, int w, int h, Bool interact) {
  if(applysizehints(c, &x, &y, &w, &h, interact))
    resizeclient(c, x, y, w, h);
}

void resizeclient(Client *c, int x, int y, int w, int h) {
  XWindowChanges wc;
  unsigned int n;
  unsigned int gapoffset;
  unsigned int gapincr;
  Client *nbc;

  wc.border_width = c->bw;

  /* Get number of clients for the selected monitor */
  for (n = 0, nbc = nexttiled(selmon->clients); nbc; nbc = nexttiled(nbc->next), n++);

  /* Do nothing if layout is floating */
  if (c->isfloating || selmon->lt[selmon->sellt]->arrange == NULL) {
    gapincr = gapoffset = 0;
  } else {
    /* Remove border and gap if layout is monocle or only one client */
    if (!monoclegap && (selmon->lt[selmon->sellt]->arrange == monocle || n == 1)) {
      gapoffset = 0;
      gapincr = 0;
      //wc.border_width = 0;
    } else {
      gapoffset = gappx;
      gapincr = 2 * gappx;
    }
  }

  c->oldx = c->x; c->x = wc.x = x + gapoffset;
  c->oldy = c->y; c->y = wc.y = y + gapoffset;
  c->oldw = c->w; c->w = wc.width = w - gapincr;
  c->oldh = c->h; c->h = wc.height = h - gapincr;

  XConfigureWindow(dpy, c->win, CWX|CWY|CWWidth|CWHeight|CWBorderWidth, &wc);
  configure(c);
  persist(c); // float geometry
  XSync(dpy, False);
}

void resizemouse(const Arg *arg) {
  int ocx, ocy;
  int nw, nh;
  Client *c;
  Monitor *m;
  XEvent ev;

  if(!(c = selmon->sel) || c->isdock)
    return;
  restack(selmon);
  ocx = c->x;
  ocy = c->y;
  if(XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
                  None, cursor[CurResize], CurrentTime) != GrabSuccess)
    return;
  XWarpPointer(dpy, None, c->win, 0, 0, 0, 0, c->w + c->bw - 1, c->h + c->bw - 1);
  do {
    XMaskEvent(dpy, MOUSEMASK|ExposureMask|SubstructureRedirectMask, &ev);
    switch(ev.type) {
    case ConfigureRequest:
    case Expose:
    case MapRequest:
      handler[ev.type](&ev);
      break;
    case MotionNotify:
      nw = MAX(ev.xmotion.x - ocx - 2 * c->bw + 1, 1);
      nh = MAX(ev.xmotion.y - ocy - 2 * c->bw + 1, 1);
      if(c->mon->wx + nw >= selmon->wx && c->mon->wx + nw <= selmon->wx + selmon->ww
         && c->mon->wy + nh >= selmon->wy && c->mon->wy + nh <= selmon->wy + selmon->wh)
        {
          if(!c->isfloating && selmon->lt[selmon->sellt]->arrange
             && (abs(nw - c->w) > snap || abs(nh - c->h) > snap))
            togglefloating(NULL);
        }
      if(!selmon->lt[selmon->sellt]->arrange || c->isfloating)
        resize(c, c->x, c->y, nw, nh, True);
      break;
    }
  } while(ev.type != ButtonRelease);
  XWarpPointer(dpy, None, c->win, 0, 0, 0, 0, c->w + c->bw - 1, c->h + c->bw - 1);
  XUngrabPointer(dpy, CurrentTime);
  while(XCheckMaskEvent(dpy, EnterWindowMask, &ev));
  if((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
    sendmon(c, m);
    selmon = m;
    focus(NULL);
  }
}

void restack(Monitor *m) {
  Client *c;
  XEvent ev;
  XWindowChanges wc;

  drawbar(m);
  if(!m->sel)
    return;
  if(m->sel->isfloating || !m->lt[m->sellt]->arrange)
    XRaiseWindow(dpy, m->sel->win);
  if(m->lt[m->sellt]->arrange) {
    wc.stack_mode = Below;
    wc.sibling = m->barwin;
    for(c = m->stack; c; c = c->snext)
      if(!c->isfloating && ISVISIBLE(c)) {
        XConfigureWindow(dpy, c->win, CWSibling|CWStackMode, &wc);
        wc.sibling = c->win;
      }
  }
  XSync(dpy, False);
  while(XCheckMaskEvent(dpy, EnterWindowMask, &ev));
}

void run(void) {
  XEvent ev;
  /* main event loop */
  XSync(dpy, False);
  while(running && !XNextEvent(dpy, &ev)) {
    if(shape_event_base >= 0 && ev.type == shape_event_base + ShapeNotify)
      shapenotify(&ev);
    else if(ev.type < LASTEvent && handler[ev.type])
      handler[ev.type](&ev); /* call handler */
  }
}

void scan(void) {
  unsigned int i, j, num;
  Window d1, d2, *wins = NULL;
  XWindowAttributes wa;

  if(XQueryTree(dpy, root, &d1, &d2, &wins, &num)) {
    for(j = 0; j < 2; j++) /* iconic first: dockapps take back their icon windows left on root */
      for(i = 0; i < num; i++) {
        if(!XGetWindowAttributes(dpy, wins[i], &wa) || wintoclient(wins[i])
           || wa.override_redirect || XGetTransientForHint(dpy, wins[i], &d1))
          continue;
        if(j ? wa.map_state == IsViewable : getstate(wins[i]) == IconicState)
          manage(wins[i], &wa);
      }
    for(i = 0; i < num; i++) { /* now the transients */
      if(!XGetWindowAttributes(dpy, wins[i], &wa))
        continue;
      if(XGetTransientForHint(dpy, wins[i], &d1)
         && (wa.map_state == IsViewable || getstate(wins[i]) == IconicState))
        manage(wins[i], &wa);
    }
    if(wins)
      XFree(wins);
  }
}

void sendmon(Client *c, Monitor *m) {
  if(c->mon == m)
    return;

  if(c->isdock) {
    Monitor *oldmon = c->mon;
    detachdock(c);
    c->mon = m;
    attachdock(c);
    // updatebarpos(m);
    updatedockpos(oldmon);
    updatedockpos(m);
    arrangedock(oldmon);
    arrangedock(m);
    focus(NULL);
    arrange(NULL);
    return;
  }

  unfocus(c, True);
  detach(c);
  detachstack(c);
  c->mon = m;
  c->tags = m->tagset[m->seltags];
  attach(c);
  attachstack(c);
  focus(NULL);
  arrange(NULL);
}

unsigned long multiplycolor(unsigned long col, double fact) {
  int r = (int)(((0xFF0000 & col) >> 16) * fact);
  int g = (int)(((0x00FF00 & col) >>  8) * fact);
  int b = (int)(((0x0000FF & col) >>  0) * fact);
  r = r > 255 ? 255 : r;
  g = g > 255 ? 255 : g;
  b = b > 255 ? 255 : b;
  return (0xFF000000 & col) | (r << 16) | (g <<  8) | (b <<  0);
}

static void drawbeveledbackground(Drawable pm, int x, int y, int w, int h, Bool inverted) {
  GC gc = XCreateGC(dpy, pm, 0, NULL);

  XSetForeground(dpy, gc, dc.norm[ColBorder]);
  XFillRectangle(dpy, pm, gc, x, y, w, h);

  XSetForeground(dpy, gc, dc.sel[ColBG]);
  XFillRectangle(dpy, pm, gc, x + 2, y + 2, w - 4, h - 4);

  float highlight_factor = inverted ? 0.5 : 1.55;
  float shadow_factor = inverted ? 1.55 : 0.5;

  XSetForeground(dpy, gc, multiplycolor(dc.sel[ColBG], highlight_factor));
  XDrawLine(dpy, pm, gc, x + 2, y + 2, x + w - 3, y + 2);
  XDrawLine(dpy, pm, gc, x + 2, y + 2, x + 2, y + h - 3);

  XSetForeground(dpy, gc, multiplycolor(dc.sel[ColBG], shadow_factor));
  XDrawLine(dpy, pm, gc, x + 3, y + h - 3, x + w - 3, y + h - 3);
  XDrawLine(dpy, pm, gc, x + w - 3, y + 3, x + w - 3, y + h - 3);

  XSetForeground(dpy, gc, multiplycolor(dc.sel[ColBG], highlight_factor));
  XDrawRectangle(dpy, pm, gc, x + 1, y + 1, w - 3, h - 3);

  XSetForeground(dpy, gc, multiplycolor(dc.sel[ColBG], shadow_factor));
  XDrawLine(dpy, pm, gc, x + 2, y + h - 2, x + w - 2, y + h - 2);
  XDrawLine(dpy, pm, gc, x + w - 2, y + 2, x + w - 2, y + h - 2);

  XFreeGC(dpy, gc);
}



static void drawdockbg(Window win) {
  XWindowAttributes wa;
  if(!XGetWindowAttributes(dpy, win, &wa))
    return;

  Pixmap bg = XCreatePixmap(dpy, win, 64, 64, wa.depth);

  drawbeveledbackground(bg, 0, 0, 64, 64, False);

  XSetWindowBackgroundPixmap(dpy, win, bg);
  XClearWindow(dpy, win);

  XFreePixmap(dpy, bg);
}


static Window createdockparent(Client *c) {
  XSetWindowAttributes wa;
  Window parent;

  // Create 64x64 parent window
  wa.override_redirect = False;
  wa.background_pixmap = None;
  wa.event_mask = ButtonPressMask|ButtonReleaseMask|ExposureMask
                  |EnterWindowMask|LeaveWindowMask|FocusChangeMask
                  |PropertyChangeMask|StructureNotifyMask|SubstructureNotifyMask;

  parent = XCreateWindow(dpy, root, c->x, c->y, 64, 64, 0,
                         DefaultDepth(dpy, screen), CopyFromParent,
                         DefaultVisual(dpy, screen),
                         CWOverrideRedirect|CWBackPixmap|CWEventMask, &wa);

  // Draw beveled background
  drawdockbg(parent);

  // Reparent dockicon into the parent at (0,0), X gives it back to root if dwm exits or dies
  XAddToSaveSet(dpy, c->dockicon);
  XReparentWindow(dpy, c->dockicon, parent, 0, 0);
  XRaiseWindow(dpy, c->dockicon);

  // Select events on dockicon
  XSelectInput(dpy, c->dockicon, EnterWindowMask|LeaveWindowMask|PointerMotionMask
               |FocusChangeMask|PropertyChangeMask|StructureNotifyMask);

  // Select events on dockmain if different
  if(c->dockicon != c->dockmain) {
    XSelectInput(dpy, c->dockmain, StructureNotifyMask|PropertyChangeMask);
  }

  // Map parent and dockicon
  XMapWindow(dpy, parent);
  XMapWindow(dpy, c->dockicon);

  return parent;
}

static Pixmap extractandscaleicon(Client *c, int w, int h) {
  int format;
  unsigned long n, extra, *p = NULL;
  Atom real;
  Pixmap iconpm = None;

  if (XGetWindowProperty(dpy, c->win, netatom[NetWMIcon], 0L, LONG_MAX, False, AnyPropertyType,
                         &real, &format, &n, &extra, (unsigned char **)&p) != Success)
    return None;
  if (n == 0 || format != 32) goto exit;
  unsigned long *bstp = p;
  uint32_t iw = *bstp++, ih = *bstp++;
  if (!iw || !ih || iw >= 512 || ih >= 512) goto exit;

  for (uint32_t sz = iw * ih, i = 0; i < sz; ++i) {
    uint32_t p = bstp[i];
    uint8_t a = p >> 24u;
    uint32_t rb = (a * (p & 0xFF00FFu)) >> 8u;
    uint32_t g = (a * (p & 0x00FF00u)) >> 8u;
    ((uint32_t *)bstp)[i] = (rb & 0xFF00FFu) | (g & 0x00FF00u) | (a << 24u);
  }

  Imlib_Image origin = imlib_create_image_using_data(iw, ih, (DATA32 *)bstp);
  if (!origin) goto exit;
  imlib_context_set_image(origin);
  imlib_image_set_has_alpha(1);
  Imlib_Image scaled = imlib_create_cropped_scaled_image(0, 0, iw, ih, w, h);
  imlib_free_image_and_decache();
  if (!scaled) goto exit;
  imlib_context_set_image(scaled);
  imlib_image_set_has_alpha(1);
  char* scaled_data = (char *)imlib_image_get_data_for_reading_only();

  XImage img = {
    w, h, 0, ZPixmap, scaled_data,
    ImageByteOrder(dpy), BitmapUnit(dpy), BitmapBitOrder(dpy), 32,
    32, 0, 32,
    0, 0, 0
  };
  XInitImage(&img);

  iconpm = XCreatePixmap(dpy, root, w, h, 32);
  GC gc = XCreateGC(dpy, iconpm, 0, NULL);
  XPutImage(dpy, iconpm, gc, &img, 0, 0, 0, 0, w, h);
  XFreeGC(dpy, gc);
  imlib_free_image_and_decache();

exit:
  XFree(p);
  return iconpm;
}

void drawwindowicon(Window win, Client *c, int x, int y, int w, int h) {
  Pixmap iconpm = extractandscaleicon(c, w, h);
  if (!iconpm)
    return;

  Picture iconpic = XRenderCreatePicture(dpy, iconpm, XRenderFindStandardFormat(dpy, PictStandardARGB32), 0, NULL);
  Picture winpic = XRenderCreatePicture(dpy, win, XRenderFindVisualFormat(dpy, DefaultVisual(dpy, screen)), 0, NULL);
  XRenderComposite(dpy, PictOpOver, iconpic, None, winpic, 0, 0, 0, 0, x, y, w, h);

  XRenderFreePicture(dpy, iconpic);
  XRenderFreePicture(dpy, winpic);
  XFreePixmap(dpy, iconpm);
}

void drawicontopixmap(Pixmap pm, Client *c, int x, int y, int w, int h) {
  Pixmap iconpm = extractandscaleicon(c, w, h);
  if (!iconpm)
    return;

  Picture iconpic = XRenderCreatePicture(dpy, iconpm, XRenderFindStandardFormat(dpy, PictStandardARGB32), 0, NULL);
  Picture destpic = XRenderCreatePicture(dpy, pm, XRenderFindVisualFormat(dpy, DefaultVisual(dpy, screen)), 0, NULL);
  XRenderComposite(dpy, PictOpOver, iconpic, None, destpic, 0, 0, 0, 0, x, y, w, h);

  XRenderFreePicture(dpy, iconpic);
  XRenderFreePicture(dpy, destpic);
  XFreePixmap(dpy, iconpm);
}

void drawminimizedtile(Client *c) {
  if(!c->minwin)
    return;

  XWindowAttributes wa;
  if(!XGetWindowAttributes(dpy, c->minwin, &wa))
    return;

  Pixmap bg = XCreatePixmap(dpy, c->minwin, 64, 64, wa.depth);

  drawbeveledbackground(bg, 0, 0, 64, 64, c == minimizedtilepressedclient);

  int icon_drawn = 0;
  int format;
  unsigned long n, extra, *p = NULL;
  Atom real;
  if (XGetWindowProperty(dpy, c->win, netatom[NetWMIcon], 0L, LONG_MAX, False, AnyPropertyType,
                         &real, &format, &n, &extra, (unsigned char **)&p) == Success) {
    if (n > 0 && format == 32) {
      unsigned long *bstp = p;
      uint32_t iw = *bstp++, ih = *bstp++;
      if (iw && ih && iw < 512 && ih < 512) {
        icon_drawn = 1;
      }
    }
    XFree(p);
  }

  if(!icon_drawn) {
    GC gc = XCreateGC(dpy, bg, 0, NULL);
    int icon_size = 36;
    int icon_x = 14;
    int icon_y = 14;
    int titlebar_height = 8;

    XSetForeground(dpy, gc, multiplycolor(dc.sel[ColBG], 0.5));
    XDrawRectangle(dpy, bg, gc, icon_x, icon_y, icon_size - 1, icon_size - 1);

    XSetForeground(dpy, gc, multiplycolor(dc.sel[ColBG], 0.5));
    XFillRectangle(dpy, bg, gc, icon_x + 1, icon_y + 1, icon_size - 2, titlebar_height);

    char name[3] = {0};
    int len = 0;
    for(int i = 0; i < 2 && c->name[i]; i++)
      name[len++] = c->name[i];
    if(len > 0) {
      int text_w = textnw(name, len);
      int h = dc.font.ascent + dc.font.descent;
      int content_height = icon_size - titlebar_height;
      int text_x = icon_x + (icon_size - text_w) / 2;
      int text_y = icon_y + titlebar_height + (content_height + h) / 2 - 2;
      XSetForeground(dpy, gc, dc.sel[ColFG]);
      if(dc.font.set)
        XmbDrawString(dpy, bg, dc.font.set, gc, text_x, text_y, name, len);
      else
        XDrawString(dpy, bg, gc, text_x, text_y, name, len);
    }

    XFreeGC(dpy, gc);
  }

  XSetWindowBackgroundPixmap(dpy, c->minwin, bg);
  XClearWindow(dpy, c->minwin);

  XFreePixmap(dpy, bg);

  if(icon_drawn) {
    drawwindowicon(c->minwin, c, 11, 11, 42, 42);
  }
}

void createminimizedtile(Client *c) {
  XSetWindowAttributes wa;
  wa.override_redirect = False;
  wa.event_mask = ButtonPressMask | ButtonReleaseMask | ExposureMask;
  wa.background_pixmap = None;

  c->minwin = XCreateWindow(dpy, root, 0, 0, 64, 64, 0,
                            DefaultDepth(dpy, screen), CopyFromParent,
                            DefaultVisual(dpy, screen),
                            CWOverrideRedirect | CWEventMask | CWBackPixmap, &wa);
  drawminimizedtile(c);
  XSelectInput(dpy, c->minwin, ButtonPressMask | ButtonReleaseMask | ExposureMask);
  XMapWindow(dpy, c->minwin);
}

void arrangeminimized(Monitor *m) {
  int x = m->mx + m->mw - 64;
  int y = m->my + m->mh - 64;
  Client *c;

  for(c = m->minimized; c; c = c->minimizednext) {
    if(c->minwin != None) {
      XMoveWindow(dpy, c->minwin, x, y);
      drawminimizedtile(c);
    }
    y -= 64;
  }
}

void minimize(Client *c) {
  if(c->tags == 0)
    return;

  Monitor *m = c->mon;
  c->tags = 0;
  showhide(m->stack);
  detach(c);
  detachstack(c);
  attachminimized(c);
  createminimizedtile(c);
  updatedockpos(m);
  arrange(m);
  arrangeminimized(m);
}

void restoreminimized(Client *c) {
  if(c->tags != 0)
    return;

  Monitor *m = c->mon;
  detachminimized(c);
  c->tags = m->tagset[m->seltags];
  attach(c);
  attachstack(c);
  if(c->minwin != None) {
    XDestroyWindow(dpy, c->minwin);
    c->minwin = None;
  }
  updatedockpos(m);
  focus(c);
  arrange(m);
  arrangeminimized(m);
}

void minimizesel(const Arg *arg) {
  if(selmon->sel) minimize(selmon->sel);
}

void restorespecificminimized(const Arg *arg) {
  Client *c;
  unsigned int i;
  /* Find the nth minimized window */
  for(c = selmon->minimized, i = 0; c && i < arg->ui; c = c->minimizednext, i++);
  if(c) restoreminimized(c);
}

void shaperect(Client *c, XRectangle *r) {
  int x1, x2;

  r->x = -1;
  r->y = (int) -borderpx;
  r->width = c->w + 2;
  r->height = c->h + titlepx+2 + bottompx+2;
  if(!c->isfloating && c->mon->lt[c->mon->sellt]->arrange == scroller) {
    // cut what is outside the side gaps (other monitor, dock, buttons), relative to inside the border
    x1 = MAX(r->x, c->mon->wx + (int)gappx - (c->x + c->bw));
    x2 = MIN(r->x + r->width, c->mon->wx + c->mon->ww - (int)gappx - (c->x + c->bw));
    if(x2 > x1) { // never empty: bordershapematches() would never match and shapenotify() would loop
      r->x = x1;
      r->width = x2 - x1;
    }
  }
}

void setshape(Client *c) {
  XRectangle r;

  if(c->w <= 0 || c->h <= 0)
    return;

  shaperect(c, &r);
  XShapeCombineRectangles(dpy, c->win, ShapeBounding, 0, 0, &r, 1, ShapeSet, Unsorted);
}

void setborder(Client *c, enum BorderType state) {
  if (c->isdock) {
    return;
  }

  XWindowAttributes wa;

  if(!XGetWindowAttributes(dpy, c->win, &wa))
    return;

  if(c->w <= 0 || c->h <= 0)
    return;

  GC gc = XCreateGC(dpy, c->win, 0, NULL);

  Pixmap border = XCreatePixmap(dpy, c->win, c->w + 2*c->bw, c->h + 2*c->bw, wa.depth);

  XSetForeground(dpy, gc, dc.norm[ColBorder]);
  XFillRectangle(dpy, border, gc, 0, 0, c->w + 2*c->bw, c->h + 2*c->bw);

  unsigned long *color = (state == StateFocused) ? dc.sel : dc.norm;

  // Title bar
  int tb = titlepx;
  XSetForeground(dpy, gc, color[ColBG]);
  XFillRectangle(dpy, border, gc, 0, c->h+c->bw+1, c->w, tb);
  // #define LERP(from, to, current) (from + (to - from) * current)
  // for (int i=0; i<tb; ++i) { // rounded, osx style
  //   XSetForeground(dpy, gc, multiplycolor(color[ColBG], LERP(1.20, 0.9,i/tb)));
  //   XDrawLine(dpy, border, gc, 0, c->h+c->bw+1+i, c->w-1, c->h+c->bw+1+i);
  // }
  // #undef LERP
  XSetForeground(dpy, gc, multiplycolor(color[ColBG], 1.55));
  XDrawRectangle(dpy, border, gc, 0, c->h+c->bw+1, c->w-1, tb-1);
  XSetForeground(dpy, gc, multiplycolor(color[ColBG], 0.5));
  XDrawLine(dpy, border, gc, 1, c->h+c->bw+1+tb-1, c->w-1,  c->h+c->bw+1+tb-1);
  XDrawLine(dpy, border, gc, c->w-1, c->h+c->bw+1+tb-1, c->w-1,  c->h+c->bw+1);
  // Title bar icon square
  XSetForeground(dpy, gc, multiplycolor(color[ColBG], 0.5));
  XDrawLine(dpy, border, gc, tb, c->h+c->bw+1, tb,  c->h+c->bw+1+tb-2);
  XSetForeground(dpy, gc, dc.norm[ColBorder]);
  XDrawLine(dpy, border, gc, tb+1, c->h+c->bw+1, tb+1,  c->h+c->bw+1+tb-1);
  XSetForeground(dpy, gc, multiplycolor(color[ColBG], 1.55));
  XDrawLine(dpy, border, gc, tb+2, c->h+c->bw+1, tb+2,  c->h+c->bw+1+tb-1);
  // Title bar minimize button highlight on press
  if (c == minimizepressedclient) {
    unsigned long min_cb_dark = multiplycolor(color[ColBG], 1.55);
    unsigned long min_cb_light = multiplycolor(color[ColBG], 0.5);
    XSetForeground(dpy, gc, min_cb_light);
    XDrawLine(dpy, border, gc, 0, c->h+c->bw+1, tb, c->h+c->bw+1);
    XDrawLine(dpy, border, gc, 0, c->h+c->bw+1, 0, c->h+c->bw+1+tb-1);
    XSetForeground(dpy, gc, min_cb_dark);
    XDrawLine(dpy, border, gc, 0, c->h+c->bw+1+tb-1, tb, c->h+c->bw+1+tb-1);
    XDrawLine(dpy, border, gc, tb, c->h+c->bw+1, tb, c->h+c->bw+1+tb-1);
  }
  // Title bar close button (same size as icon square)
  int cb_w = tb + 3;
  int cb_x = c->w - cb_w;
  int cb_y = c->h + c->bw + 1;
  unsigned long cb_dark = multiplycolor(color[ColBG], c == closepressedclient ? 1.55 : 0.5);
  unsigned long cb_light = multiplycolor(color[ColBG], c == closepressedclient ? 0.5 : 1.55);
  // Close button separator line (copy of icon square style)
  XSetForeground(dpy, gc, cb_dark);
  XDrawLine(dpy, border, gc, cb_x, cb_y, cb_x, cb_y + tb - 2);
  XSetForeground(dpy, gc, dc.norm[ColBorder]);
  XDrawLine(dpy, border, gc, cb_x + 1, cb_y, cb_x + 1, cb_y + tb - 1);
  XSetForeground(dpy, gc, cb_light);
  XDrawLine(dpy, border, gc, cb_x + 2, cb_y, cb_x + 2, cb_y + tb - 1);
  if (c == closepressedclient) {
    XSetForeground(dpy, gc, cb_light);
    XDrawLine(dpy, border, gc, cb_x + 2, cb_y, c->w - 1, cb_y);
    XSetForeground(dpy, gc, cb_dark);
    XDrawLine(dpy, border, gc, cb_x + 2, cb_y + tb - 1, c->w - 1, cb_y + tb - 1);
    XDrawLine(dpy, border, gc, c->w - 1, cb_y, c->w - 1, cb_y + tb - 1);
  }
  // Close button X (thick cross, centered, same color as title text)
  int x_margin = 4;
  int x_box_x = cb_x + 3;
  int x_span = tb - 2 * x_margin;
  int x0 = x_box_x + (tb - x_span) / 2;
  int y0 = cb_y + (tb - x_span) / 2;
  int x1 = x0 + x_span - 2;
  int y1 = y0 + x_span - 2;
  int diag_len = MIN(x1 - x0, y1 - y0);
  XSetForeground(dpy, gc, color[ColFG]);
  /* Thin diagonal XDrawLine rasterization differs across X servers. */
  for (int i = 0; i <= diag_len; ++i) {
    XFillRectangle(dpy, border, gc, x0 + i, y0 + i, 2, 1);
    XFillRectangle(dpy, border, gc, x1 - i, y0 + i, 2, 1);
  }
  // Title bar float mark
  if (c->isfloating) {
    int float_x = cb_x - tb + 2;
    XSetForeground(dpy, gc, multiplycolor(color[ColBG], 1.55));
    XDrawRectangle(dpy, border, gc, float_x, c->h +c->bw + (tb/2)-2, 4, 4);
    XSetForeground(dpy, gc, multiplycolor(color[ColBG], 0.5));
    XDrawLine(dpy, border, gc, float_x, c->h +c->bw + (tb/2)+2, float_x + 4, c->h +c->bw + (tb/2)+2);
    XDrawLine(dpy, border, gc, float_x + 4, c->h +c->bw + (tb/2)+2, float_x + 4, c->h +c->bw + (tb/2)-2);
  }
  // Bottom bar
  int bh = bottompx;
  XSetForeground(dpy, gc, color[ColBG]);
  XFillRectangle(dpy, border, gc, 0, c->h+1, c->w, bh);
  XSetForeground(dpy, gc, multiplycolor(color[ColBG], 1.55));
  XDrawRectangle(dpy, border, gc, 0, c->h+1, c->w-1, bh-1);
  XSetForeground(dpy, gc, multiplycolor(color[ColBG], 0.5));
  XDrawLine(dpy, border, gc, 1, c->h+1+bh-1, c->w-1,  c->h+1+bh-1);
  XDrawLine(dpy, border, gc, c->w-1, c->h+1+bh-1, c->w-1,  c->h+1);
  for (int off = 1; off < c->w; off += (c->w - 25*2 -1)) {
    XSetForeground(dpy, gc, multiplycolor(color[ColBG], 0.5));
    XDrawLine(dpy, border, gc, off+24, c->h+1+bh-1, off+24,  c->h+1);
    XSetForeground(dpy, gc, multiplycolor(color[ColBG], 1.55));
    XDrawLine(dpy, border, gc, off+25, c->h+1+bh-1, off+25,  c->h+2);
  }
  // Title
  XSetForeground(dpy, gc, color[ColFG]);
  char name[256] = {0};
  strncpy(name, c->name, 255);
  int len, olen = strlen(name);
  for(len = olen; textnw(name, len) > c->w - 50; len--);
  if (len) {
    if (len < olen) for (int i=len; i>len - 3; name[--i] = '.');
    int h = dc.font.ascent + dc.font.descent;
    int x = c->w/2 - textnw(name,len)/2 + h/2;
    int y = c->h+c->bw + titlepx/2 - h/2 + dc.font.ascent +1;
    if(dc.font.set)
      XmbDrawString(dpy, border, dc.font.set, gc, x, y, name, len);
    else
      XDrawString(dpy, border, gc, x, y, name, len);
  }
  // Icon
  {
    int format;
    unsigned long n, extra, *p = NULL;
    Atom real;
    uint32_t dstw = 12, dsth = 12;

    if (XGetWindowProperty(dpy, c->win, netatom[NetWMIcon], 0L, LONG_MAX, False, AnyPropertyType,
                           &real, &format, &n, &extra, (unsigned char **)&p) == Success) {
      if (n == 0 || format != 32) goto exit;
      unsigned long *bstp = p;
      uint32_t w = *bstp++, h = *bstp++;
      if (!w || !h || w >= 512 || h >= 512) goto exit;

      for (uint32_t sz = w * h, i = 0; i < sz; ++i) {
        uint32_t p = bstp[i];
        uint8_t a = p >> 24u;
        uint32_t rb = (a * (p & 0xFF00FFu)) >> 8u;
        uint32_t g = (a * (p & 0x00FF00u)) >> 8u;
        ((uint32_t *)bstp)[i] = (rb & 0xFF00FFu) | (g & 0x00FF00u) | (a << 24u);
      }

      Imlib_Image origin = imlib_create_image_using_data(w, h, (DATA32 *)bstp);
      if (!origin) goto exit;
      imlib_context_set_image(origin);
      imlib_image_set_has_alpha(1);
      Imlib_Image scaled = imlib_create_cropped_scaled_image(0, 0, w, h, dstw, dsth);
      imlib_free_image_and_decache();
      if (!scaled) goto exit;
      imlib_context_set_image(scaled);
      imlib_image_set_has_alpha(1);
      char* scaled_data =  (char *)imlib_image_get_data_for_reading_only();

      XImage img = {
        dstw, dsth, 0, ZPixmap, scaled_data,
        ImageByteOrder(dpy), BitmapUnit(dpy), BitmapBitOrder(dpy), 32,
        /*depth:*/32, 0, 32,
        0, 0, 0
      };
      XInitImage(&img);

      Pixmap pm = XCreatePixmap(dpy, c->win, dstw, dsth, 32);
      GC gc = XCreateGC(dpy, pm, 0, NULL);
      XPutImage(dpy, pm, gc, &img, 0, 0, 0, 0, dstw, dsth);
      imlib_free_image_and_decache();
      XFreeGC(dpy, gc);

      Picture pic = XRenderCreatePicture(dpy, pm, XRenderFindStandardFormat(dpy, PictStandardARGB32), 0, NULL);
      Picture bpic = XRenderCreatePicture(dpy, border, XRenderFindVisualFormat(dpy, wa.visual), 0, NULL);
      XRenderComposite(dpy, PictOpOver, pic, None, bpic, 0, 0, 0, 0, 2, c->h+c->bw+3, dstw, dsth);

      XFreePixmap(dpy, pm);
      XRenderFreePicture(dpy, pic);
      XRenderFreePicture(dpy, bpic);
    }
  exit:
    XFree(p);
  }

  XSetWindowBorderPixmap(dpy, c->win, border);
  XFreePixmap(dpy,border);
  XFreeGC(dpy,gc);
  setshape(c);
}

void setclientstate(Client *c, long state) {
  long data[] = { state, None };

  XChangeProperty(dpy, c->win, wmatom[WMState], wmatom[WMState], 32,
                  PropModeReplace, (unsigned char *)data, 2);
}

/* kept on the window itself, so manage() can restore it after a restart or a crash */
void persist(Client *c) {
  long data[] = { c->tags, c->mon->num, c->isfullscreen ? c->oldstate : c->isfloating, c->x, c->y, c->w, c->h };

  XChangeProperty(dpy, c->win, wmatom[WMClient], XA_CARDINAL, 32,
                  PropModeReplace, (unsigned char *)data, 7);
}

Bool sendevent(Client *c, Atom proto) {
  int n;
  Atom *protocols;
  Bool exists = False;
  XEvent ev;
  Window win = c->win;

  // For dockapps, send events to the actual dockapp window, not the parent wrapper
  if(c->isdock && c->dockicon)
    win = c->dockicon;

  if(XGetWMProtocols(dpy, win, &protocols, &n)) {
    while(!exists && n--)
      exists = protocols[n] == proto;
    XFree(protocols);
  }
  if(exists) {
    ev.type = ClientMessage;
    ev.xclient.window = win;
    ev.xclient.message_type = wmatom[WMProtocols];
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = proto;
    ev.xclient.data.l[1] = CurrentTime;
    XSendEvent(dpy, win, False, NoEventMask, &ev);
  }
  return exists;
}

void setfocus(Client *c) {
  if(!c->neverfocus)
    XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
  sendevent(c, wmatom[WMTakeFocus]);
}

void setfullscreen(Client *c, Bool fullscreen) {
  if(fullscreen) {
    XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
                    PropModeReplace, (unsigned char*)&netatom[NetWMFullscreen], 1);
    c->isfullscreen = True;
    c->oldstate = c->isfloating;
    c->oldbw = c->bw;
    c->bw = 0;
    c->isfloating = True;
    resizeclient(c, c->mon->mx, c->mon->my, c->mon->mw, c->mon->mh);
    XRaiseWindow(dpy, c->win);
  }
  else {
    XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
                    PropModeReplace, (unsigned char*)0, 0);
    c->isfullscreen = False;
    c->isfloating = c->oldstate;
    c->bw = c->oldbw;
    c->x = c->oldx;
    c->y = c->oldy;
    c->w = c->oldw;
    c->h = c->oldh;
    resizeclient(c, c->x, c->y, c->w, c->h);
    arrange(c->mon);
  }
}

void setlayout(const Arg *arg) {
  if(!arg || !arg->v || arg->v != selmon->lt[selmon->sellt]) {
    selmon->pertag->sellts[selmon->pertag->curtag] ^= 1;
    selmon->sellt = selmon->pertag->sellts[selmon->pertag->curtag];
  }
  if(arg && arg->v) {
    selmon->pertag->ltidxs[selmon->pertag->curtag][selmon->sellt] = (Layout *)arg->v;
    selmon->lt[selmon->sellt] = selmon->pertag->ltidxs[selmon->pertag->curtag][selmon->sellt];
  }
  strncpy(selmon->ltsymbol, selmon->lt[selmon->sellt]->symbol, sizeof selmon->ltsymbol);
  if(selmon->sel)
    arrange(selmon);
  else
    drawbar(selmon);
}

/* popup at the pointer listing the layouts, a click picks one on release, release outside cancels */
void layoutmenu(const Arg *arg) {
  int i, x, y, w = 0, h, hl = -1, drawn = -2, pressed = 0;
  XSetWindowAttributes wa = { .override_redirect = True };
  Drawable bar = dc.drawable;
  Window win;
  XEvent ev;

  if(!getrootptr(&x, &y))
    return;
  for(i = 0; i < LENGTH(layouts); i++)
    w = MAX(w, TEXTW(layouts[i].symbol) + 4);
  h = LENGTH(layouts) * dc.h + 4;
  x = MIN(x, selmon->mx + selmon->mw - w);
  y = MIN(y, selmon->my + selmon->mh - h);
  win = XCreateWindow(dpy, root, x, y, w, h, 0, DefaultDepth(dpy, screen), CopyFromParent,
                      DefaultVisual(dpy, screen), CWOverrideRedirect, &wa);
  XMapRaised(dpy, win);
  if(XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
                  None, cursor[CurNormal], CurrentTime) == GrabSuccess)
    do {
      if(hl != drawn) { // hovered row inverted, current layout raised like the selected tag
        dc.drawable = XCreatePixmap(dpy, root, w, h, DefaultDepth(dpy, screen));
        drawpanel(0, 0, w, h);
        for(i = 0, dc.x = 2, dc.w = w - 4; i < LENGTH(layouts); i++) {
          dc.y = 2 + i * dc.h;
          drawtext(layouts[i].symbol, dc.sel, i == hl, i == hl || &layouts[i] == selmon->lt[selmon->sellt]);
        }
        XSetWindowBackgroundPixmap(dpy, win, dc.drawable);
        XClearWindow(dpy, win);
        XFreePixmap(dpy, dc.drawable);
        dc.drawable = bar;
        drawn = hl;
      }
      XMaskEvent(dpy, MOUSEMASK|ExposureMask|SubstructureRedirectMask, &ev);
      if(ev.type == ConfigureRequest || ev.type == Expose || ev.type == MapRequest)
        handler[ev.type](&ev);
      else { // motion and button events share the x_root/y_root layout
        i = ev.xmotion.y_root - y - 2;
        hl = ev.xmotion.x_root >= x && ev.xmotion.x_root < x + w && i >= 0 && i < LENGTH(layouts) * dc.h ? i / dc.h : -1;
        pressed |= ev.type == ButtonPress; // ignore the release of the opening click
      }
    } while(ev.type != ButtonRelease || !pressed);
  XUngrabPointer(dpy, CurrentTime);
  XDestroyWindow(dpy, win);
  if(pressed && hl >= 0)
    setlayout(&(Arg){ .v = &layouts[hl] });
}

/* arg > 1.0 will set mfact absolutly */
void setmfact(const Arg *arg) {
  float f;

  if(!arg || !selmon->lt[selmon->sellt]->arrange)
    return;
  f = arg->f < 1.0 ? arg->f + selmon->mfact : arg->f - 1.0;
  if(f < 0.1 || f > 0.9)
    return;
  selmon->mfact = selmon->pertag->mfacts[selmon->pertag->curtag] = f;
  arrange(selmon);
}

void setup(void) {
  XSetWindowAttributes wa;

  /* clean up any zombies immediately */
  sigchld(0);

  /* init screen */
  screen = DefaultScreen(dpy);
  root = RootWindow(dpy, screen);
  initfont(font);
  sw = DisplayWidth(dpy, screen);
  sh = DisplayHeight(dpy, screen);
  dc.h = dc.font.height + 2;
  bh = dc.h + 4 + barmargin; // floating panel around the wells
  updategeom();
  {
    int shape_error_base;
    if(!XShapeQueryExtension(dpy, &shape_event_base, &shape_error_base)) {
      shape_event_base = -1;
      fprintf(stderr, "dwm: No SHAPE extension available, I'll look crappy.\n");
    }
  }
  /* init atoms */
  wmatom[WMProtocols] = XInternAtom(dpy, "WM_PROTOCOLS", False);
  wmatom[WMDelete] = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
  wmatom[WMState] = XInternAtom(dpy, "WM_STATE", False);
  wmatom[WMTakeFocus] = XInternAtom(dpy, "WM_TAKE_FOCUS", False);
  wmatom[WMClient] = XInternAtom(dpy, "_DWM_CLIENT", False);
  netatom[NetActiveWindow] = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
  netatom[NetSupported] = XInternAtom(dpy, "_NET_SUPPORTED", False);
  netatom[NetWMName] = XInternAtom(dpy, "_NET_WM_NAME", False);
  netatom[NetWMState] = XInternAtom(dpy, "_NET_WM_STATE", False);
  netatom[NetWMFullscreen] = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
  netatom[NetWMWindowType] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
  netatom[NetWMWindowTypeDialog] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DIALOG", False);
  netatom[NetWMIcon] = XInternAtom(dpy, "_NET_WM_ICON", False);
  /* init cursors */
  cursor[CurNormal] = XCreateFontCursor(dpy, XC_left_ptr);
  cursor[CurResize] = XCreateFontCursor(dpy, XC_sizing);
  cursor[CurMove] = XCreateFontCursor(dpy, XC_fleur);
  /* init appearance */
  dc.norm[ColBorder] = getcolor(normbordercolor);
  dc.norm[ColBG] = getcolor(normbgcolor);
  dc.norm[ColFG] = getcolor(normfgcolor);
  dc.sel[ColBorder] = getcolor(selbordercolor);
  dc.sel[ColBG] = getcolor(selbgcolor);
  dc.sel[ColFG] = getcolor(selfgcolor);
  dc.well[ColBorder] = dc.norm[ColBorder];
  dc.well[ColBG] = dc.norm[ColBG];
  dc.well[ColFG] = dc.norm[ColFG];
  dc.drawable = XCreatePixmap(dpy, root, DisplayWidth(dpy, screen), bh, DefaultDepth(dpy, screen));
  dc.gc = XCreateGC(dpy, root, 0, NULL);
  XSetLineAttributes(dpy, dc.gc, 1, LineSolid, CapButt, JoinMiter);
  if(!dc.font.set)
    XSetFont(dpy, dc.gc, dc.font.xfont->fid);
  /* init bars */
  updatebars();
  updatestatus();
  /* EWMH support per view */
  XChangeProperty(dpy, root, netatom[NetSupported], XA_ATOM, 32,
                  PropModeReplace, (unsigned char *) netatom, NetLast);
  /* select for events */
  wa.cursor = cursor[CurNormal];
  wa.event_mask = SubstructureRedirectMask|SubstructureNotifyMask|ButtonPressMask|PointerMotionMask
    |EnterWindowMask|LeaveWindowMask|StructureNotifyMask|PropertyChangeMask;
  XChangeWindowAttributes(dpy, root, CWEventMask|CWCursor, &wa);
  XSelectInput(dpy, root, wa.event_mask);
  grabkeys();
}

void showhide(Client *c) {
  if(!c)
    return;
  persist(c); // every arrange: catches tag, monitor, floating and minimize changes
  if(ISVISIBLE(c)) { /* show clients top down */
    XMoveWindow(dpy, c->win, c->x, c->y);
    if((!c->mon->lt[c->mon->sellt]->arrange || c->isfloating) && !c->isfullscreen) {
      resize(c, c->x, c->y, c->w, c->h, False);
      setshape(c); // drop the scroller clip, resize() skips unchanged geometry
    }
    showhide(c->snext);
  }
  else { /* hide clients bottom up */
    showhide(c->snext);
    XMoveWindow(dpy, c->win, WIDTH(c) * -2, c->y);
  }
}

void sigchld(int unused) {
  if(signal(SIGCHLD, sigchld) == SIG_ERR)
    die("Can't install SIGCHLD handler");
  while(0 < waitpid(-1, NULL, WNOHANG));
}

void spawn(const Arg *arg) {
  if(fork() == 0) {
    if(dpy)
      close(ConnectionNumber(dpy));
    setsid();
    execvp(((char **)arg->v)[0], (char **)arg->v);
    fprintf(stderr, "dwm: execvp %s", ((char **)arg->v)[0]);
    perror(" failed");
    exit(EXIT_SUCCESS);
  }
}

void tag(const Arg *arg) {
  if(!selmon->sel || selmon->sel->isdock || !(arg->ui & TAGMASK))
    return;
  selmon->sel->tags = arg->ui & TAGMASK;
  focus(NULL);
  arrange(selmon);
}

void tagmon(const Arg *arg) {
  if(!selmon->sel || !mons->next)
    return;
  sendmon(selmon->sel, dirtomon(arg->i));
}

int textnw(const char *text, unsigned int len) {
  XRectangle r;

  if(dc.font.set) {
    XmbTextExtents(dc.font.set, text, len, NULL, &r);
    return r.width;
  }
  return XTextWidth(dc.font.xfont, text, len);
}

void tile(Monitor *m) {
  unsigned int i, n, h, mw, my, ty;
  Client *c;

  for(n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
  if(n == 0)
    return;

  if(n > m->nmaster)
    mw = m->nmaster ? m->ww * m->mfact : gappx;
  else
    mw = m->ww;
  for(i = my = ty = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++)
    if(i < m->nmaster) {
      h = (m->wh - my) / (MIN(n, m->nmaster) - i);
      resize(c, m->wx - (c->bw-1), m->wy + my, mw - 2, h - c->bw - (bottompx+2), False);
      my += HEIGHT(c);
    }
    else {
      h = (m->wh - ty) / (n - i);
      resize(c, m->wx + mw - gappx - (c->bw-1), m->wy + ty, m->ww - mw - 2 + gappx, h - c->bw - (bottompx+2), False);
      ty += HEIGHT(c);
    }
}

/* columns of width mfact in a strip scrolled just enough to keep the focused one visible */
void scroller(Monitor *m) {
  int i, n, a = 0, cw, x, vw = m->ww - gappx;
  Client *c, *s;

  for(s = m->stack; s && (s->isfloating || !ISVISIBLE(s) || s->isdock); s = s->snext);
  for(n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++)
    if(c == s)
      a = n;
  cw = n == 1 ? vw : vw * m->mfact;
  if(a * cw < m->scroll)
    m->scroll = a * cw;
  else if((a + 1) * cw > m->scroll + vw)
    m->scroll = (a + 1) * cw - vw;
  m->scroll = MAX(0, MIN(m->scroll, n * cw - vw));
  for(i = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++) {
    x = i * cw - m->scroll;
    if(x + cw <= (int)gappx || x + (int)gappx >= vw) { // nothing on screen: hide like showhide()
      c->x = WIDTH(c) * -2;
      XMoveWindow(dpy, c->win, c->x, c->y);
    }
    else // partly visible columns are cut by shaperect()
      resize(c, m->wx + x - (c->bw-1), m->wy, cw + gappx - 2, m->wh - c->bw - (bottompx+2), False);
  }
  scrollbuttons(m, m->scroll > 0, m->scroll < n * cw - vw);
}

/* bar styled buttons filling the side gaps up to the columns, as tall as them */
void scrollbuttons(Monitor *m, Bool left, Bool right) {
  int i, w = (int)gappx - (int)barmargin, h = m->wh - 2*(int)gappx;
  Drawable bar = dc.drawable;
  Pixmap pm;

  for(i = 0; i < 2; i++) {
    if(!(i ? right : left) || w <= 0 || h <= 0) {
      XUnmapWindow(dpy, m->scrollwin[i]);
      continue;
    }
    pm = XCreatePixmap(dpy, root, w, h, DefaultDepth(dpy, screen));
    dc.drawable = pm;
    drawpanel(0, 0, w, h);
    drawcentered(i ? ">" : "<", 0, 0, w, h, dc.sel[ColFG]);
    dc.drawable = bar;
    XMoveResizeWindow(dpy, m->scrollwin[i], m->wx + (i ? m->ww - (int)gappx : (int)barmargin), m->wy + gappx, w, h);
    XSetWindowBackgroundPixmap(dpy, m->scrollwin[i], pm);
    XClearWindow(dpy, m->scrollwin[i]);
    XFreePixmap(dpy, pm);
    XMapWindow(dpy, m->scrollwin[i]);
  }
}

void togglebar(const Arg *arg) {
  selmon->showbar = !selmon->showbar; // per monitor, not per tag
  updatebarpos(selmon);
  updatedockpos(selmon);
  XMoveResizeWindow(dpy, selmon->barwin, selmon->wx_org, selmon->by, selmon->ww_org, bh);
  arrange(selmon);
}

void togglefloating(const Arg *arg) {
  if(!selmon->sel || selmon->sel->isdock)
    return;
  selmon->sel->isfloating = !selmon->sel->isfloating || selmon->sel->isfixed;
  if(selmon->sel->isfloating)
    resize(selmon->sel, selmon->sel->x, selmon->sel->y,
           selmon->sel->w, selmon->sel->h, False);
  arrange(selmon);
}

void togglescratch(const Arg *arg) {
  Client *c;
  unsigned int found = 0;

  for (c = selmon->clients; c && !(found = c->tags & scratchtag); c = c->next);
  if (found) {
    unsigned int newtagset = selmon->tagset[selmon->seltags] ^ scratchtag;
    if (newtagset) {
      selmon->tagset[selmon->seltags] = newtagset;
      focus(NULL);
      arrange(selmon);
    }
    if (ISVISIBLE(c)) {
      focus(c);
      restack(selmon);
    }
  } else
    spawn(arg);
}

void toggletag(const Arg *arg) {
  unsigned int newtags;

  if(!selmon->sel || selmon->sel->isdock)
    return;
  newtags = selmon->sel->tags ^ (arg->ui & TAGMASK);
  if(newtags) {
    selmon->sel->tags = newtags;
    focus(NULL);
    arrange(selmon);
  }
}

void toggleview(const Arg *arg) {
  if(selmon->sel && selmon->sel->isdock)
    return;
  unsigned int newtagset = selmon->tagset[selmon->seltags] ^ (arg->ui & TAGMASK);
  if(newtagset) {
    selmon->tagset[selmon->seltags] = newtagset;
    focus(NULL);
    arrange(selmon);
  }
}

void unfocus(Client *c, Bool setfocus) {
  if(!c)
    return;
  if(closepressedclient == c)
    closepressedclient = NULL;
  if(minimizepressedclient == c)
    minimizepressedclient = NULL;
  if(!c->isdock)
    grabbuttons(c, False);
  //XSetWindowBorder(dpy, c->win, dc.norm[ColBorder]);
  setborder(c, StateNormal);
  if(setfocus)
    XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
}

void unmanage(Client *c, Bool destroyed) {
  Monitor *m = c->mon;
  XWindowChanges wc;

  if(closepressedclient == c)
    closepressedclient = NULL;
  if(minimizepressedclient == c)
    minimizepressedclient = NULL;
  if(minimizedtilepressedclient == c)
    minimizedtilepressedclient = NULL;
  if(barcursorclient == c)
    ungrabbarcursor();

  if(c->isdock) {
    detachdock(c);
    if(!destroyed) {
      XGrabServer(dpy);
      XSetErrorHandler(xerrordummy);

      // Destroy tile parent (dockicon is child, will be auto-destroyed)
      XDestroyWindow(dpy, c->win);

      // If dockicon != dockmain, explicitly destroy dockmain
      if(c->dockicon != c->dockmain) {
        XDestroyWindow(dpy, c->dockmain);
      }

      XSync(dpy, False);
      XSetErrorHandler(xerror);
      XUngrabServer(dpy);
    }
    free(c);
    updatedockpos(m);
    arrange(m);
    arrangedock(m);
    drawbars();
    return;
  }

  if(c->tags == 0) {
    detachminimized(c);
    if(c->minwin != None)
      XDestroyWindow(dpy, c->minwin);
    free(c);
    focus(NULL);
    arrange(m);
    return;
  }

  detach(c);
  detachstack(c);
  if(!destroyed) {
    wc.border_width = c->oldbw;
    XGrabServer(dpy);
    XSetErrorHandler(xerrordummy);
    XConfigureWindow(dpy, c->win, CWBorderWidth, &wc);
    XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
    setclientstate(c, WithdrawnState);
    XSync(dpy, False);
    XSetErrorHandler(xerror);
    XUngrabServer(dpy);
  }
  free(c);
  focus(NULL);
  arrange(m);
}

void unmapnotify(XEvent *e) {
  Client *c;
  XUnmapEvent *ev = &e->xunmap;

  // a dockicon is unmapped when re-adopted after a restart, docks go away on DestroyNotify
  if((c = wintoclient(ev->window)) && !(c->isdock && ev->window == c->dockicon)) {
    if(ev->send_event)
      setclientstate(c, WithdrawnState);
    else
      unmanage(c, False);
  }
}

void updatebars(void) {
  Monitor *m;
  int i;
  XSetWindowAttributes wa = {
    .override_redirect = True,
    .background_pixmap = ParentRelative,
    .event_mask = ButtonPressMask|ExposureMask
  };
  for(m = mons; m; m = m->next) {
    if (m->barwin) continue;
    m->barwin = XCreateWindow(dpy, root, m->wx, m->by, m->ww, bh, 0, DefaultDepth(dpy, screen),
                              CopyFromParent, DefaultVisual(dpy, screen),
                              CWOverrideRedirect|CWBackPixmap|CWEventMask, &wa);
    XDefineCursor(dpy, m->barwin, cursor[CurNormal]);
    XMapRaised(dpy, m->barwin);
    // mapped by drawpager() while the bar is hidden
    m->pagerwin = XCreateWindow(dpy, root, m->mx + m->mw - 64, m->my, 64, 64, 0, DefaultDepth(dpy, screen),
                                CopyFromParent, DefaultVisual(dpy, screen),
                                CWOverrideRedirect|CWBackPixmap|CWEventMask, &wa);
    XDefineCursor(dpy, m->pagerwin, cursor[CurNormal]);
    // mapped by scrollbuttons() in the scroller layout
    for(i = 0; i < 2; i++) {
      m->scrollwin[i] = XCreateWindow(dpy, root, 0, 0, 1, 1, 0, DefaultDepth(dpy, screen),
                                      CopyFromParent, DefaultVisual(dpy, screen),
                                      CWOverrideRedirect|CWBackPixmap|CWEventMask, &wa);
      XDefineCursor(dpy, m->scrollwin[i], cursor[CurNormal]);
    }
  }
}

void updatebarpos(Monitor *m) {
  m->wy = m->my;
  m->wh = m->mh;
  if(m->showbar) {
    m->wh -= bh;
    m->by = m->topbar ? m->wy : m->wy + m->wh;
    m->wy = m->topbar ? m->wy + bh : m->wy;
  }
  else
    m->by = -bh;
}

Bool updategeom(void) {
  Bool dirty = False;

#ifdef XINERAMA
  if(XineramaIsActive(dpy)) {
    int i, j, n, nn;
    Client *c;
    Monitor *m;
    XineramaScreenInfo *info = XineramaQueryScreens(dpy, &nn);
    XineramaScreenInfo *unique = NULL;

    for(n = 0, m = mons; m; m = m->next, n++);
    /* only consider unique geometries as separate screens */
    if(!(unique = (XineramaScreenInfo *)malloc(sizeof(XineramaScreenInfo) * nn)))
      die("fatal: could not malloc() %u bytes\n", sizeof(XineramaScreenInfo) * nn);
    for(i = 0, j = 0; i < nn; i++)
      if(isuniquegeom(unique, j, &info[i]))
        memcpy(&unique[j++], &info[i], sizeof(XineramaScreenInfo));
    XFree(info);
    nn = j;
    if(n <= nn) {
      for(i = 0; i < (nn - n); i++) { /* new monitors available */
        for(m = mons; m && m->next; m = m->next);
        if(m)
          m->next = createmon();
        else
          mons = createmon();
      }
      for(i = 0, m = mons; i < nn && m; m = m->next, i++)
        if(i >= n
           || (unique[i].x_org != m->mx || unique[i].y_org != m->my
               || unique[i].width != m->mw || unique[i].height != m->mh))
          {
            dirty = True;
            m->num = i;
            m->mx = unique[i].x_org;
            m->my = unique[i].y_org;
            m->mw = unique[i].width;
            m->mh = unique[i].height;
            m->wx = m->mx;
            m->wy = m->my;
            m->ww = m->mw;
            m->wh = m->mh;
            updatebarpos(m);
          }
    }
    else { /* less monitors available nn < n */
      for(i = nn; i < n; i++) {
        for(m = mons; m && m->next; m = m->next);
        while(m->clients) {
          dirty = True;
          c = m->clients;
          m->clients = c->next;
          detachstack(c);
          c->mon = mons;
          attach(c);
          attachstack(c);
        }
        if(m == selmon)
          selmon = mons;
        cleanupmon(m);
      }
    }
    free(unique);
  }
  else
#endif /* XINERAMA */
    /* default monitor setup */
    {
      if(!mons)
        mons = createmon();
      if(mons->mw != sw || mons->mh != sh) {
        dirty = True;
        mons->mw = sw;
        mons->mh = sh;
        mons->wx = mons->mx;
        mons->wy = mons->my;
        mons->ww = mons->mw;
        mons->wh = mons->mh;
        updatebarpos(mons);
      }
    }
  if(dirty) {
    Monitor *m;
    selmon = mons;
    selmon = wintomon(root);
    for(m = mons; m; m = m->next)
      updatedockpos(m);
  }
  return dirty;
}

void updatenumlockmask(void) {
  unsigned int i, j;
  XModifierKeymap *modmap;

  numlockmask = 0;
  modmap = XGetModifierMapping(dpy);
  for(i = 0; i < 8; i++)
    for(j = 0; j < modmap->max_keypermod; j++)
      if(modmap->modifiermap[i * modmap->max_keypermod + j]
         == XKeysymToKeycode(dpy, XK_Num_Lock))
        numlockmask = (1 << i);
  XFreeModifiermap(modmap);
}

void updatesizehints(Client *c) {
  long msize;
  XSizeHints size;

  if(!XGetWMNormalHints(dpy, c->win, &size, &msize))
    /* size is uninitialized, ensure that size.flags aren't used */
    size.flags = PSize;
  if(size.flags & PBaseSize) {
    c->basew = size.base_width;
    c->baseh = size.base_height;
  }
  else if(size.flags & PMinSize) {
    c->basew = size.min_width;
    c->baseh = size.min_height;
  }
  else
    c->basew = c->baseh = 0;
  if(size.flags & PResizeInc) {
    c->incw = size.width_inc;
    c->inch = size.height_inc;
  }
  else
    c->incw = c->inch = 0;
  if(size.flags & PMaxSize) {
    c->maxw = size.max_width;
    c->maxh = size.max_height;
  }
  else
    c->maxw = c->maxh = 0;
  if(size.flags & PMinSize) {
    c->minw = size.min_width;
    c->minh = size.min_height;
  }
  else if(size.flags & PBaseSize) {
    c->minw = size.base_width;
    c->minh = size.base_height;
  }
  else
    c->minw = c->minh = 0;
  if(size.flags & PAspect) {
    c->mina = (float)size.min_aspect.y / size.min_aspect.x;
    c->maxa = (float)size.max_aspect.x / size.max_aspect.y;
  }
  else
    c->maxa = c->mina = 0.0;
  c->isfixed = (c->maxw && c->minw && c->maxh && c->minh
                && c->maxw == c->minw && c->maxh == c->minh);
}

void updatetitle(Client *c) {
  if(!gettextprop(c->win, netatom[NetWMName], c->name, sizeof c->name))
    gettextprop(c->win, XA_WM_NAME, c->name, sizeof c->name);
  if(c->name[0] == '\0') /* hack to mark broken clients */
    strcpy(c->name, broken);
}

void updatestatus(void) {
  Monitor *m;
  if(!gettextprop(root, XA_WM_NAME, stext, sizeof(stext)))
    strcpy(stext, "dwm-"VERSION);
  for (m = mons; m; m = m->next)
    drawbar(m);
}

void updatewindowtype(Client *c) {
  Atom state = getatomprop(c, netatom[NetWMState]);
  Atom wtype = getatomprop(c, netatom[NetWMWindowType]);

  if(state == netatom[NetWMFullscreen])
    setfullscreen(c, True);

  if(wtype == netatom[NetWMWindowTypeDialog])
    c->isfloating = True;
}

void updatewmhints(Client *c) {
  XWMHints *wmh;

  if((wmh = XGetWMHints(dpy, c->win))) {
    if(c == selmon->sel && wmh->flags & XUrgencyHint) {
      wmh->flags &= ~XUrgencyHint;
      XSetWMHints(dpy, c->win, wmh);
    }
    else
      c->isurgent = (wmh->flags & XUrgencyHint) ? True : False;
    if(wmh->flags & InputHint)
      c->neverfocus = !wmh->input;
    else
      c->neverfocus = False;
    XFree(wmh);
  }
}

void view(const Arg *arg) {
  int i;
  unsigned int tmptag;

  if((arg->ui & TAGMASK) == selmon->tagset[selmon->seltags])
    return;
  selmon->seltags ^= 1; /* toggle sel tagset */
  if(arg->ui & TAGMASK) {
    selmon->pertag->prevtag = selmon->pertag->curtag;
    selmon->tagset[selmon->seltags] = arg->ui & TAGMASK;
    if(arg->ui == ~0)
      selmon->pertag->curtag = 0;
    else {
      for (i=0; !(arg->ui & 1 << i); i++) ;
      selmon->pertag->curtag = i + 1;
    }
  } else {
    tmptag = selmon->pertag->prevtag;
    selmon->pertag->prevtag = selmon->pertag->curtag;
    selmon->pertag->curtag = tmptag;
  }
  selmon->nmaster = selmon->pertag->nmasters[selmon->pertag->curtag];
  selmon->mfact = selmon->pertag->mfacts[selmon->pertag->curtag];
  selmon->sellt = selmon->pertag->sellts[selmon->pertag->curtag];
  selmon->lt[selmon->sellt] = selmon->pertag->ltidxs[selmon->pertag->curtag][selmon->sellt];
  selmon->lt[selmon->sellt^1] = selmon->pertag->ltidxs[selmon->pertag->curtag][selmon->sellt^1];
  focus(NULL);
  arrange(selmon);
}

Client *wintoclient(Window w) {
  Client *c;
  Monitor *m;

  for(m = mons; m; m = m->next)
    for(c = m->clients; c; c = c->next)
      if(c->win == w)
        return c;

  for(m = mons; m; m = m->next) {
    for(c = m->dock; c; c = c->docknext) {
      if(c->win == w)
        return c;
      // Check dockicon and dockmain
      if(c->dockicon == w || c->dockmain == w)
        return c;
    }
  }

  // Check minimized tile windows
  for(m = mons; m; m = m->next) {
    for(c = m->minimized; c; c = c->minimizednext) {
      if(c->minwin == w)
        return c;
    }
  }

  return NULL;
}

Monitor *wintomon(Window w) {
  int x, y;
  Client *c;
  Monitor *m;

  if(w == root && getrootptr(&x, &y))
    return recttomon(x, y, 1, 1);
  for(m = mons; m; m = m->next)
    if(w == m->barwin || w == m->pagerwin || w == m->scrollwin[0] || w == m->scrollwin[1])
      return m;
  if((c = wintoclient(w)))
    return c->mon;
  return selmon;
}

/* There's no way to check accesses to destroyed windows, thus those cases are
 * ignored (especially on UnmapNotify's).  Other types of errors call Xlibs
 * default error handler, which may call exit.  */
int xerror(Display *dpy, XErrorEvent *ee) {
  if(ee->error_code == BadWindow
     || (ee->request_code == X_SetInputFocus && ee->error_code == BadMatch)
     || (ee->request_code == X_PolyText8 && ee->error_code == BadDrawable)
     || (ee->request_code == X_PolyFillRectangle && ee->error_code == BadDrawable)
     || (ee->request_code == X_PolySegment && ee->error_code == BadDrawable)
     || (ee->request_code == X_ConfigureWindow && ee->error_code == BadMatch)
     || (ee->request_code == X_GrabButton && ee->error_code == BadAccess)
     || (ee->request_code == X_GrabKey && ee->error_code == BadAccess)
     || (ee->request_code == X_CopyArea && ee->error_code == BadDrawable))
    return 0;
  fprintf(stderr, "dwm: fatal error: request code=%d, error code=%d\n",
          ee->request_code, ee->error_code);
  return xerrorxlib(dpy, ee); /* may call exit */
}

int xerrordummy(Display *dpy, XErrorEvent *ee) {
  return 0;
}

/* Startup Error handler to check if another window manager
 * is already running. */
int xerrorstart(Display *dpy, XErrorEvent *ee) {
  die("dwm: another window manager is already running\n");
  return -1;
}

void zoom(const Arg *arg) {
  Client *c = selmon->sel;

  if(!selmon->sel)
    return;

  // Special case for dockapps: move to front of dock list
  if(selmon->sel->isdock) {
    detachdock(selmon->sel);
    attachdockfront(selmon->sel);
    arrangedock(selmon);
    return;
  }

  if(!selmon->lt[selmon->sellt]->arrange
     || selmon->sel->isfloating)
    return;

  if(c == nexttiled(selmon->clients))
    if(!c || !(c = nexttiled(c->next)))
      return;
  pop(c);
}

int main(int argc, char *argv[]) {
  if(argc == 2 && !strcmp("-v", argv[1]))
    die("dwm-"VERSION", © 2006-2011 dwm engineers, see LICENSE for details\n");
  else if(argc != 1)
    die("usage: dwm [-v]\n");
  if(!setlocale(LC_CTYPE, "") || !XSupportsLocale())
    fputs("warning: no locale support\n", stderr);
  if(!(dpy = XOpenDisplay(NULL)))
    die("dwm: cannot open display\n");
  checkotherwm();
  setup();
  scan();
  run();
  cleanup();
  XCloseDisplay(dpy);
  return EXIT_SUCCESS;
}
