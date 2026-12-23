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
