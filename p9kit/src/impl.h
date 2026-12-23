/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/* internal to the library */
typedef struct Kdata Kdata;

struct Kdata {
	char *name;
	char *text;
};

extern Kdata kthemedata[];	/* theme_data.c, generated from themes/ */
extern Kdata kicondata[];	/* icons_data.c, generated from icons/ */

extern Kclass *kbuiltin[];	/* every built-in class, nil-terminated */

Knode*	khit(Kit*, Knode*, Point);
void	kmeasure(Kit*, Knode*);
int	kpadparse(Knode*, char*);
int	kspace(Kit*, int units);
void	kboxdraw(Kit*, Knode*, Image*);
Image*	kstatecol(Kit*, Knode*, int idle, int hover, int press);
Knode*	koverlay(Kit*, char *id, char *class);
void	kfreeoverlay(Kit*, Knode*);
void	kclosenode(Kit*, Knode*);
void	kpopuplayout(Kit*);
void	kpopupdraw(Kit*, Image*);
int	kpopupmouse(Kit*, Mouse*);
int	kpopupkey(Kit*, Rune);
int	kbasemouse(Kit*, Knode *scope, Mouse);
void	kmenuopenat(Kit*, Knode *menu, Rectangle anchor, int side, Knode *opener);
Knode*	kdialogscope(Kit*);
enum { Sbelow, Sright, Spoint };
void	kdrawnode(Kit*, Knode*, Image*);
int	kdialogenter(Kit*, Knode*);
Knode*	kdeepest(Knode*, Point);
void	ktipdraw(Kit*, Image*);
int	ktipmouse(Kit*, Mouse*);
int	ktiphide(Kit*);

/* the bar beside a scroll or a textarea, inside its right edge */
enum { Bar = 6, Gutter = 12 };
Rectangle	kbartrack(Rectangle);
Rectangle	kbarthumb(Rectangle, int content, int scroll);

/* text in lines: wrap.c */
typedef struct Kline Kline;
typedef struct Kwrap Kwrap;

struct Kline {
	int start, end;		/* byte offsets; end leaves out the newline */
	int soft;		/* broken to fit, not by a newline */
};

struct Kwrap {
	int ver, width;		/* what it was made for */
	Font *font;
	int n, max;
	Kline line[1];
};

Kwrap*	kwrap(Kit*, Knode*, int font, int width);
int	kwrapline(Kwrap*, int off);
int	kwrapx(Kit*, int font, char*, int from, int to);
int	kwrapoff(Kit*, int font, char*, Kline*, int x);
void	kwrapdraw(Kit*, Image*, Point, int font, Image*, char*, int from, int to);
char*	kunescape(char*);
char*	kescape(char*);

/* editing: edit.c, w_field.c, w_textarea.c */
int	keditable(Knode*);
int	kistextarea(Knode*);
int	knextrune(char*, int);
int	kprevrune(char*, int);
void	kselrange(Knode*, int*, int*);
int	keditmouse(Kit*, Knode*, int, Mouse*, int off);
int	keditkey(Kit*, Knode*, Rune);
int	keditoff(Kit*, Knode*, Point);
Knode*	keditmenu(Kit*);
void	keditmenuprep(Kit*, Knode*, Point);
int	kfieldoff(Kit*, Knode*, Point);
int	ktextoff(Kit*, Knode*, Point);
void	ktextreveal(Kit*, Knode*);
char*	ktextinitial(Kit*, Knode*);
