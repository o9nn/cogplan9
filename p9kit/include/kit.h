/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * kit: a themed widget framework for Plan 9's draw(3).
 *
 * Include after <u.h> <libc.h> <draw.h> <thread.h> <mouse.h> <keyboard.h>.
 * See README.md for the layout language, the theme tokens and how to
 * add a widget.
 */
typedef struct Kattr Kattr;
typedef struct Kclass Kclass;
typedef struct Kevent Kevent;
typedef struct Kit Kit;
typedef struct Knode Knode;
typedef struct Ktheme Ktheme;
typedef void Khandler(Kevent*);

enum { Kmaxopen = 8 };	/* menus and dialogs showing at once */

/* colour tokens: every widget draws with these, never with literal colours */
enum {
	Cbg,		/* window background */
	Csurface,	/* bars, cards */
	Craised,	/* secondary buttons, knobs */
	Cborder,
	Ctext,
	Cmuted,
	Cprimary,
	Cprimaryhover,
	Conprimary,	/* text and icons on Cprimary */
	Cdanger,
	Condanger,
	Chover,
	Cpress,
	Cfield,		/* inside of inputs and lists */
	Cselect,
	Conselect,
	Cfocus,		/* keyboard focus ring */
	Ncolor
};

enum { Fbody, Fbold, Ftitle, Nfont };

/* event types sent to handlers */
enum { Kclick, Kchange, Ksubmit, Kselect, Kclose };	/* Kclose: a dialog was closed, by any means */

/* what a widget's mouse function is being told */
enum { Mdown, Mdrag, Mup, Mmove, Mleave, Mwheel };

/* class flags */
enum {
	Kfocusable	= 1<<0,
	Kbox		= 1<<1,		/* may contain other elements */
	Kfillx		= 1<<2,		/* stretches across a column */
	Kfilly		= 1<<3,		/* stretches across a row */
	Kpick		= 1<<4,		/* a box that shows only the child numbered by its value */
	Kpopup		= 1<<5,		/* its children are shown in a popup, never inline */
	Kwheel		= 1<<6,		/* takes the mouse wheel for the elements inside it */
};

struct Kattr {
	char *key;
	char *val;
};

struct Ktheme {
	char *name;
	ulong rgb[Ncolor];
	Image *col[Ncolor];
	Image *black;
	char *fontname[Nfont];
	Font *font[Nfont];
	int radius;		/* corner radius of controls */
	int control;		/* height of buttons and fields */
	int space;		/* spacing unit; default padding and gaps are multiples */
	int attached;
};

struct Kclass {
	char *name;
	int flags;
	int (*init)(Kit*, Knode*);		/* -1 with kiterror set if attributes are bad */
	void (*measure)(Kit*, Knode*);		/* set n->want */
	void (*arrange)(Kit*, Knode*);		/* boxes: place children inside n->r */
	void (*draw)(Kit*, Knode*, Image*);
	int (*mouse)(Kit*, Knode*, int, Mouse*);	/* 1 if a redraw is needed */
	int (*key)(Kit*, Knode*, Rune);
};

struct Knode {
	Kclass *class;
	char *id;
	Kattr *attr;
	int nattr;
	Knode *parent, *child, *last, *next;
	int line;
	Rectangle r;		/* where it is now */
	Point want;		/* natural size */
	int grow, fixw, fixh;
	int padx, pady, gap;
	int hidden, disabled;
	char *text;
	int value;		/* on/off, slider 0-100, selected row or tab */
	int scroll, cursor, hot;
	int mark;		/* text: the other end of the selection; the same as cursor when there is none */
	int goal;		/* textarea: the column Up and Down keep to, or -1 */
	int ver;		/* counts changes to text */
	struct Kwrap *wrap;	/* text broken into lines */
	char **item;
	int nitem;
	Khandler *fn;
	void *aux;
	Rectangle pop;		/* a menu's popup, when it shows; a submenu's r is its row in the parent */
};

struct Kevent {
	int type;
	Kit *kit;
	Knode *node;
	void *aux;
};

struct Kit {
	char *title;
	char *dir;		/* where relative file names are looked up */
	char *themesrc;		/* the window's theme= value */
	char *themepath;	/* its file, when it names one */
	int winw, winh;
	Ktheme *theme;
	Knode *root;
	Knode *hover, *press, *focus;
	int focusring;		/* focus came from the keyboard, so show it */
	int buttons;
	int relayout;
	int again;		/* wrapped text changed height: lay out once more */

	/* menus and dialogs: defined at the left margin after the main element */
	Knode *overlay;		/* every menu and dialog, chained through next */
	Knode *open[Kmaxopen];	/* what is showing, bottom first: dialogs, then menus above them */
	Knode *opener[Kmaxopen];	/* the button that opened a menu, if any */
	Knode *savefocus[Kmaxopen];	/* focus to give back when a dialog closes */
	Rectangle anchor[Kmaxopen];	/* what a menu was placed against */
	int side[Kmaxopen];		/* and how: below it, to its right, or at a point */
	int nopen;

	/* tooltips: tip= on any element */
	Knode *tip;		/* the element with tip= under the pointer */
	Knode *tipblock;	/* pressed: no tip for it until the pointer leaves */
	vlong tipsince;		/* when the pointer reached it (nsec) */
	int tipshown;

	/* text: selection and clipboard */
	Knode *editmenu;	/* Cut, Copy, Paste on button 3; made when first needed */
	Mouse mouse;		/* the last event, for scrolling while a selection is dragged outside */
	int extend;		/* this press extends the selection (Shift, where the system reports it) */
	int chorded;		/* this press cut or pasted with button 2 or 3 */
	int nclick;		/* 2 a double click, 3 a triple */
	Knode *clicknode;
	ulong clickmsec;
	Point clickxy;
};

/* building a UI */
Kit*	kitparse(char *layout, char *dir);
int	kitthemetext(Kit*, char *theme);
void	kitfree(Kit*);
char*	kiterror(void);
char*	kitfmt(Kit*, int standalone);
int	kitbind(Kit*, char *id, Khandler*, void *aux);
Knode*	kitget(Kit*, char *id);
void	kregister(Kclass*);
Kclass*	kclass(char *name);

/* running it */
void	kitrun(Kit*);
void	kitattach(Kit*);
void	kitlayout(Kit*, Rectangle);
void	kitdraw(Kit*, Image*);
int	kitmouse(Kit*, Mouse);
int	kitkey(Kit*, Rune);
int	kittick(Kit*);			/* call a few times a second: 1 if a redraw is needed */
void	kscrollto(Kit*, Knode*);	/* scroll every scroll around it so it shows */

/* elements */
char*	kattr(Knode*, char *key);
int	kattrint(Knode*, char *key, int def);
int	kattris(Knode*, char *key, char *val);
void	ksettext(Knode*, char*);
void	kitemsclear(Knode*);
void	kitemadd(Knode*, char*);
void	kemit(Kit*, Knode*, int type);
void	kfocus(Kit*, Knode*);

/* text in a field or textarea; offsets are in bytes */
void	ksetsel(Kit*, Knode*, int from, int to);	/* select, with the cursor at to; equal for none */
char*	kgetsel(Knode*);			/* a copy of the selected text; free it */
int	kinsert(Kit*, Knode*, char*);		/* in place of the selection; 1 if anything changed */
int	kcut(Kit*, Knode*);
int	kcopy(Kit*, Knode*);
int	kpaste(Kit*, Knode*);
void	ksnarfput(char*);			/* the system clipboard */
char*	ksnarfget(void);			/* nil if it is empty; free it */

/* menus and dialogs */
int	kitaddlayout(Kit*, char *layout);	/* more menus and dialogs, in the layout language */
int	kmenuopen(Kit*, char *id, Point);	/* a menu with its corner at a point */
int	kdialogopen(Kit*, char *id);
void	kmenubutton(Kit*, Knode*);		/* open the menu a button with menu= names */
void	kclose(Kit*);			/* the topmost menu or dialog */
void	kcloseall(Kit*);
Knode*	kcontextat(Kit*, Point);		/* the context= menu for a point, or nil */
int	kalert(Kit*, char *title, char *text, char *buttons, Khandler*, void *aux);

/* themes */
Ktheme*	kthemenew(char *builtin);
int	kthemeload(Ktheme*, char *text);
void	kthemeattach(Ktheme*);
void	kthemefree(Ktheme*);
int	kcolorindex(char *name);
extern char *kcolorname[];

/* painting: the effects libdraw lacks, built from cached masks */
void	kfill(Image*, Rectangle, int radius, Image *col);
void	kstroke(Image*, Rectangle, int radius, int width, Image *col);
void	kshadow(Image*, Rectangle, int radius, int blur, int dy, int alpha);
int	kicon(Image*, Rectangle, char *name, Image *col);
int	kiconexists(char *name);
void	ktext(Kit*, Image*, Rectangle, int font, Image *col, char *s, int align);
int	ktextwidth(Kit*, int font, char *s);
int	ktextnwidth(Kit*, int font, char *s, int nbytes);
int	kfontheight(Kit*, int font);
void	kfocusring(Kit*, Knode*, Image*, Rectangle, int radius);
void	kpaintreset(void);

/* the platform file: the only code that differs between plan9port and Plan 9 */
int	kplatopen(char *title, int w, int h);
void	kplatresize(int w, int h);
char*	kplatgetsnarf(void);	/* nil if there is none */
void	kplatputsnarf(char*);

/* helpers shared by widgets and tools */
void*	kmalloc(ulong);
char*	kstrdup(char*);
char*	kreadfile(char *path);
void	kseterror(char *fmt, ...);
int	kloaditems(Kit*, Knode*, char *spec, int sep);
