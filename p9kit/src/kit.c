/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/* the element tree: classes, parsing the layout language, writing it back out */
#include <u.h>
#include <libc.h>
#include <ctype.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

static Kclass **extra;
static int nextra;
static int adding;	/* kitaddlayout: id clashes are checked afterwards */

void
kregister(Kclass *c)
{
	extra = realloc(extra, (nextra+1)*sizeof extra[0]);
	if(extra == nil)
		sysfatal("out of memory");
	extra[nextra++] = c;
}

Kclass*
kclass(char *name)
{
	int i;

	for(i=0; i<nextra; i++)
		if(strcmp(extra[i]->name, name) == 0)
			return extra[i];
	for(i=0; kbuiltin[i] != nil; i++)
		if(strcmp(kbuiltin[i]->name, name) == 0)
			return kbuiltin[i];
	return nil;
}

int
kspace(Kit *k, int units)
{
	return k->theme->space*units;
}

static int
isident(char *s)
{
	if(!isalpha((uchar)*s) && *s != '_')
		return 0;
	for(; *s; s++)
		if(!isalnum((uchar)*s) && *s != '_')
			return 0;
	return 1;
}

static Knode*
find(Knode *n, char *id)
{
	Knode *c, *f;

	if(n == nil)
		return nil;
	if(n->id != nil && strcmp(n->id, id) == 0)
		return n;
	for(c=n->child; c!=nil; c=c->next)
		if((f = find(c, id)) != nil)
			return f;
	return nil;
}

Knode*
kitget(Kit *k, char *id)
{
	Knode *o, *f;

	if((f = find(k->root, id)) != nil)
		return f;
	for(o=k->overlay; o!=nil; o=o->next)
		if((f = find(o, id)) != nil)
			return f;
	return nil;
}

/* a menu or dialog defined at the left margin */
Knode*
koverlay(Kit *k, char *id, char *class)
{
	Knode *o;

	if(id == nil)
		return nil;
	for(o=k->overlay; o!=nil; o=o->next)
		if(strcmp(o->id, id) == 0 && (class == nil || strcmp(o->class->name, class) == 0))
			return o;
	return nil;
}

int
kitbind(Kit *k, char *id, Khandler *fn, void *aux)
{
	Knode *n;

	n = kitget(k, id);
	if(n == nil){
		kseterror("no element has id '%s'", id);
		return -1;
	}
	n->fn = fn;
	n->aux = aux;
	return 0;
}

void
kemit(Kit *k, Knode *n, int type)
{
	Kevent e;
	Knode *d;

	if(n->fn != nil){
		e.type = type;
		e.kit = k;
		e.node = n;
		e.aux = n->aux;
		n->fn(&e);
	}
	k->relayout = 1;	/* a handler may have changed text or items */
	if(type != Kclick)
		return;
	if(kattrint(n, "close", 0)){
		for(d=n; d->parent!=nil; d=d->parent)
			;
		if(strcmp(d->class->name, "dialog") == 0)
			kclosenode(k, d);
	}
	if(kattr(n, "opens") != nil)
		kdialogopen(k, kattr(n, "opens"));
}

void
kfocus(Kit *k, Knode *n)
{
	k->focus = n;
	kscrollto(k, n);
}

static void
freenode(Knode *n)
{
	Knode *c, *next;
	int i;

	if(n == nil)
		return;
	for(c=n->child; c!=nil; c=next){
		next = c->next;
		freenode(c);
	}
	for(i=0; i<n->nattr; i++){
		free(n->attr[i].key);
		free(n->attr[i].val);
	}
	free(n->attr);
	for(i=0; i<n->nitem; i++)
		free(n->item[i]);
	free(n->item);
	free(n->id);
	free(n->text);
	free(n->wrap);
	free(n);
}

static int
within(Knode *n, Knode *o)
{
	for(; n!=nil; n=n->parent)
		if(n == o)
			return 1;
	return 0;
}

void
kfreeoverlay(Kit *k, Knode *o)
{
	Knode **l;
	int i;

	/* nothing may keep pointing into it */
	if(within(k->hover, o))
		k->hover = nil;
	if(within(k->press, o))
		k->press = nil;
	if(within(k->focus, o))
		k->focus = nil;
	if(within(k->tip, o) || within(k->tipblock, o)){
		k->tip = k->tipblock = nil;
		k->tipshown = 0;
	}
	for(i=0; i<k->nopen; i++)
		if(within(k->savefocus[i], o))
			k->savefocus[i] = nil;
	for(l=&k->overlay; *l!=nil; l=&(*l)->next)
		if(*l == o){
			*l = o->next;
			o->next = nil;
			freenode(o);
			return;
		}
}

void
kitfree(Kit *k)
{
	Knode *o, *next;

	if(k == nil)
		return;
	freenode(k->root);
	freenode(k->editmenu);
	for(o=k->overlay; o!=nil; o=next){
		next = o->next;
		o->next = nil;
		freenode(o);
	}
	kthemefree(k->theme);
	free(k->title);
	free(k->dir);
	free(k->themesrc);
	free(k->themepath);
	free(k);
}

/* pad=8 or pad=vertical,horizontal */
int
kpadparse(Knode *n, char *v)
{
	char *c;

	n->pady = n->padx = atoi(v);
	c = strchr(v, ',');
	if(c != nil)
		n->padx = atoi(c+1);
	return n->padx >= 0 && n->pady >= 0 ? 0 : -1;
}

static int
settheme(Kit *k, char *name)
{
	Ktheme *t;
	char *path, *text;

	t = kthemenew(name);
	path = nil;
	if(t == nil){
		if(name[0] == '/' || k->dir == nil)
			path = kstrdup(name);
		else
			path = smprint("%s/%s", k->dir, name);
		text = kreadfile(path);
		if(text == nil){
			kseterror("theme '%s' is not built in and %s cannot be read", name, path);
			free(path);
			return -1;
		}
		t = kthemenew("dark");
		if(kthemeload(t, text) < 0){
			free(text);
			free(path);
			kthemefree(t);
			return -1;
		}
		free(text);
	}
	kthemefree(k->theme);
	k->theme = t;
	free(k->themesrc);
	k->themesrc = kstrdup(name);
	free(k->themepath);
	k->themepath = path;
	return 0;
}

/* replace the theme with one given as text over the dark defaults: what generated programs use */
int
kitthemetext(Kit *k, char *text)
{
	Ktheme *t;

	t = kthemenew("dark");
	if(kthemeload(t, text) < 0){
		kthemefree(t);
		return -1;
	}
	kthemefree(k->theme);
	k->theme = t;
	return 0;
}

static Knode*
mknode(Kit *k, Kclass *c, char **tok, int n, int ln)
{
	Knode *nd;
	char *eq, *v;
	int i;

	nd = kmalloc(sizeof *nd);
	nd->class = c;
	nd->line = ln;
	nd->padx = nd->pady = nd->gap = -1;
	nd->hot = -1;
	for(i=1; i<n; i++){
		eq = strchr(tok[i], '=');
		if(eq == nil || eq == tok[i]){
			kseterror("line %d: expected key=value, got %s", ln, tok[i]);
			goto Bad;
		}
		*eq++ = 0;
		if(kattr(nd, tok[i]) != nil){
			kseterror("line %d: %s is given twice", ln, tok[i]);
			goto Bad;
		}
		nd->attr = realloc(nd->attr, (nd->nattr+1)*sizeof nd->attr[0]);
		if(nd->attr == nil)
			sysfatal("out of memory");
		nd->attr[nd->nattr].key = kstrdup(tok[i]);
		nd->attr[nd->nattr].val = kstrdup(eq);
		nd->nattr++;
	}
	v = kattr(nd, "id");
	if(v != nil){
		if(!isident(v)){
			kseterror("line %d: id '%s' must be letters, digits and _", ln, v);
			goto Bad;
		}
		if(!adding && kitget(k, v) != nil){
			kseterror("line %d: id '%s' is used twice", ln, v);
			goto Bad;
		}
		nd->id = kstrdup(v);
	}
	v = kattr(nd, "text");
	nd->text = kstrdup(v != nil ? v : "");
	nd->cursor = nd->mark = strlen(nd->text);
	nd->goal = -1;
	nd->grow = kattrint(nd, "grow", 0);
	nd->fixw = kattrint(nd, "w", 0);
	nd->fixh = kattrint(nd, "h", 0);
	nd->value = kattrint(nd, "value", 0);
	nd->disabled = kattrint(nd, "disabled", 0) != 0;
	nd->hidden = kattrint(nd, "hidden", 0) != 0;
	nd->gap = kattrint(nd, "gap", -1);
	v = kattr(nd, "pad");
	if(v != nil && kpadparse(nd, v) < 0){
		kseterror("line %d: pad must be a number or vertical,horizontal", ln);
		goto Bad;
	}
	if(nd->grow < 0 || nd->fixw < 0 || nd->fixh < 0){
		kseterror("line %d: grow, w and h cannot be negative", ln);
		goto Bad;
	}
	v = kattr(nd, "icon");
	if(v != nil && !kiconexists(v)){
		kseterror("line %d: there is no icon named '%s'", ln, v);
		goto Bad;
	}
	if(c->init != nil && c->init(k, nd) < 0)
		goto Bad;
	return nd;
Bad:
	freenode(nd);
	return nil;
}

static int
isoverlay(Kclass *c)
{
	return strcmp(c->name, "menu") == 0 || strcmp(c->name, "dialog") == 0;
}

/* what may go where, beyond 'only boxes contain things' */
static int
placeok(Knode *parent, Kclass *c, Knode *n, int ln)
{
	int inmenu;

	inmenu = parent != nil && strcmp(parent->class->name, "menu") == 0;
	if(parent == nil){
		if(isoverlay(c) && n->id == nil){
			kseterror("line %d: a %s at the left margin needs an id", ln, c->name);
			return 0;
		}
		return 1;
	}
	if(strcmp(c->name, "dialog") == 0){
		kseterror("line %d: a dialog goes at the left margin, not inside another element", ln);
		return 0;
	}
	if(strcmp(c->name, "item") == 0 && !inmenu){
		kseterror("line %d: an item goes inside a menu", ln);
		return 0;
	}
	if(strcmp(c->name, "menu") == 0 && !inmenu){
		kseterror("line %d: a menu goes at the left margin, or inside another menu as a submenu", ln);
		return 0;
	}
	if(strcmp(c->name, "menu") == 0 && n->text[0] == 0){
		kseterror("line %d: a submenu needs text=", ln);
		return 0;
	}
	if(inmenu && strcmp(c->name, "item") != 0 && strcmp(c->name, "menu") != 0
	&& strcmp(c->name, "divider") != 0 && strcmp(c->name, "label") != 0){
		kseterror("line %d: a menu holds items, submenus, dividers and labels, not a %s", ln, c->name);
		return 0;
	}
	return 1;
}

/* menu=, context= and opens= must name a menu or dialog that exists */
static int
checkrefs(Kit *k, Knode *n)
{
	static char *ref[][2] = { "menu", "menu", "context", "menu", "opens", "dialog" };
	Knode *c;
	char *v;
	int i;

	for(i=0; i<nelem(ref); i++){
		v = kattr(n, ref[i][0]);
		if(v == nil || (i == 0 && strcmp(n->class->name, "button") != 0))
			continue;
		if(koverlay(k, v, ref[i][1]) == nil){
			kseterror("line %d: %s=%s names no %s at the left margin", n->line, ref[i][0], v, ref[i][1]);
			return -1;
		}
	}
	for(c=n->child; c!=nil; c=c->next)
		if(checkrefs(k, c) < 0)
			return -1;
	return 0;
}

static int
checkallrefs(Kit *k)
{
	Knode *o;

	if(k->root != nil && checkrefs(k, k->root) < 0)
		return -1;
	for(o=k->overlay; o!=nil; o=o->next)
		if(checkrefs(k, o) < 0)
			return -1;
	return 0;
}

/*
 * The layout language: one element per line, children indented one
 * tab further than their parent.  See README.md.  With more set, only
 * menus and dialogs may be added (kitaddlayout).
 */
static int
parseinto(Kit *k, char *layout, int more)
{
	Knode *n, *o, *stack[32];
	Kclass *c;
	char *copy, *p, *e, *eq, *tok[48];
	int i, d, depth, nt, ln;

	depth = -1;
	copy = kstrdup(layout);
	ln = 0;
	for(p=copy; p!=nil && *p!=0; p=e){
		ln++;
		e = strchr(p, '\n');
		if(e != nil)
			*e++ = 0;
		for(d=0; *p=='\t'; p++)
			d++;
		i = *p == ' ';
		while(*p==' ' || *p=='\t' || *p=='\r')
			p++;
		if(*p==0 || *p=='#')
			continue;
		if(i){
			kseterror("line %d: indent with tabs, one per level", ln);
			goto Bad;
		}
		nt = tokenize(p, tok, nelem(tok));
		if(nt == 0)
			continue;
		if(strcmp(tok[0], "window") == 0){
			if(more || d != 0 || nt < 3 || atoi(tok[1]) < 50 || atoi(tok[2]) < 50){
				kseterror("line %d: expected 'window width height' at the left margin", ln);
				goto Bad;
			}
			k->winw = atoi(tok[1]);
			k->winh = atoi(tok[2]);
			for(i=3; i<nt; i++){
				eq = strchr(tok[i], '=');
				if(eq == nil){
					kseterror("line %d: expected key=value, got %s", ln, tok[i]);
					goto Bad;
				}
				*eq++ = 0;
				if(strcmp(tok[i], "title") == 0){
					free(k->title);
					k->title = kstrdup(eq);
				}else if(strcmp(tok[i], "theme") == 0){
					if(settheme(k, eq) < 0)
						goto Bad;
				}else{
					kseterror("line %d: window has no setting '%s'", ln, tok[i]);
					goto Bad;
				}
			}
			continue;
		}
		c = kclass(tok[0]);
		if(c == nil){
			kseterror("line %d: unknown element '%s'", ln, tok[0]);
			goto Bad;
		}
		if(d > depth+1 || d >= nelem(stack)){
			kseterror("line %d: indented too far", ln);
			goto Bad;
		}
		if(d == 0 && !isoverlay(c) && (more || k->root != nil)){
			kseterror(more ? "line %d: only menus and dialogs can be added" :
				"line %d: only one element can be at the left margin; put the rest inside a col or row", ln);
			goto Bad;
		}
		if(d > 0 && !(stack[d-1]->class->flags & Kbox)){
			kseterror("line %d: a %s cannot contain other elements", ln, stack[d-1]->class->name);
			goto Bad;
		}
		n = mknode(k, c, tok, nt, ln);
		if(n == nil)
			goto Bad;
		if(!placeok(d > 0 ? stack[d-1] : nil, c, n, ln)){
			freenode(n);
			goto Bad;
		}
		if(d == 0 && isoverlay(c)){
			if(k->overlay == nil)
				k->overlay = n;
			else{
				for(o=k->overlay; o->next!=nil; o=o->next)
					;
				o->next = n;
			}
		}else if(d == 0)
			k->root = n;
		else{
			n->parent = stack[d-1];
			if(n->parent->last != nil)
				n->parent->last->next = n;
			else
				n->parent->child = n;
			n->parent->last = n;
		}
		stack[d] = n;
		depth = d;
	}
	free(copy);
	if(checkallrefs(k) < 0)
		return -1;
	k->relayout = 1;
	return 0;
Bad:
	free(copy);
	return -1;
}

Kit*
kitparse(char *layout, char *dir)
{
	Kit *k;

	k = kmalloc(sizeof *k);
	k->title = kstrdup("kit");
	k->winw = 640;
	k->winh = 420;
	k->theme = kthemenew("dark");
	if(dir != nil)
		k->dir = kstrdup(dir);
	if(parseinto(k, layout, 0) < 0){
		kitfree(k);
		return nil;
	}
	if(k->root == nil){
		kseterror(k->overlay == nil ? "the layout has no elements" : "the layout has no main element, only menus and dialogs");
		kitfree(k);
		return nil;
	}
	return k;
}

/*
 * Add menus and dialogs to a running UI.  One whose id is already
 * defined replaces it, unless it is showing.
 */
static int
countid(Knode *n, char *id, Knode **skip, int nskip)
{
	Knode *c;
	int i, cnt;

	for(i=0; i<nskip; i++)
		if(n == skip[i])
			return 0;
	cnt = n->id != nil && strcmp(n->id, id) == 0;
	for(c=n->child; c!=nil; c=c->next)
		cnt += countid(c, id, skip, nskip);
	return cnt;
}

static int
idsunique(Kit *k, Knode *n, Knode **skip, int nskip)
{
	Knode *c, *o;
	int cnt;

	if(n->id != nil){
		cnt = countid(k->root, n->id, skip, nskip);
		for(o=k->overlay; o!=nil; o=o->next)
			cnt += countid(o, n->id, skip, nskip);
		if(cnt > 1){
			kseterror("line %d: id '%s' is used twice", n->line, n->id);
			return 0;
		}
	}
	for(c=n->child; c!=nil; c=c->next)
		if(!idsunique(k, c, skip, nskip))
			return 0;
	return 1;
}

/*
 * Add menus and dialogs to a running UI.  One with the id of a menu
 * or dialog already defined replaces it, unless that one is showing.
 */
int
kitaddlayout(Kit *k, char *layout)
{
	Knode *o, *first, *last, *next, *old, *repl[64];
	int i, nrepl, r;

	for(last=k->overlay; last!=nil && last->next!=nil; last=last->next)
		;
	adding = 1;
	r = parseinto(k, layout, 1);
	adding = 0;
	first = last != nil ? last->next : k->overlay;
	nrepl = 0;
	if(r == 0)
		for(o=first; o!=nil; o=o->next)
			for(old=k->overlay; old!=first; old=old->next)
				if(strcmp(old->id, o->id) == 0 && nrepl < nelem(repl)){
					for(i=0; i<k->nopen; i++)
						if(k->open[i] == old){
							kseterror("%s is showing and cannot be replaced", old->id);
							r = -1;
						}
					repl[nrepl++] = old;
					break;
				}
	for(o=first; r==0 && o!=nil; o=o->next)
		if(!idsunique(k, o, repl, nrepl))
			r = -1;
	if(r < 0){
		for(o=first; o!=nil; o=next){
			next = o->next;
			kfreeoverlay(k, o);
		}
		return -1;
	}
	for(i=0; i<nrepl; i++)
		kfreeoverlay(k, repl[i]);
	return checkallrefs(k);
}

static void
fmtnode(Kit *k, Fmt *f, Knode *n, int depth, int standalone)
{
	Knode *c;
	Fmt g;
	char *s, *e, *t;
	int i, j;

	for(i=0; i<depth; i++)
		fmtprint(f, "\t");
	fmtprint(f, "%s", n->class->name);
	for(i=0; i<n->nattr; i++){
		if(standalone && strcmp(n->attr[i].key, "items") == 0 && n->attr[i].val[0] == '@'){
			fmtstrinit(&g);
			for(j=0; j<n->nitem; j++)
				fmtprint(&g, "%s%s", j>0 ? "|" : "", n->item[j]);
			s = fmtstrflush(&g);
			fmtprint(f, " items=%q", s);
			free(s);
		}else if(standalone && kistextarea(n) && strcmp(n->attr[i].key, "text") == 0 && n->attr[i].val[0] == '@'
		&& (s = ktextinitial(k, n)) != nil){
			e = kescape(s);
			t = smprint("%s%s", e[0] == '@' ? "\\" : "", e);	/* not a file name */
			fmtprint(f, " text=%q", t);
			free(t);
			free(e);
			free(s);
		}else
			fmtprint(f, " %s=%q", n->attr[i].key, n->attr[i].val);
	}
	fmtprint(f, "\n");
	for(c=n->child; c!=nil; c=c->next)
		fmtnode(k, f, c, depth+1, standalone);
}

/*
 * The layout as text.  With standalone set it depends on no other
 * file: item files are folded in and a theme file is left out (the
 * caller embeds the theme text and passes it to kitthemetext).
 */
char*
kitfmt(Kit *k, int standalone)
{
	Fmt f;
	Knode *o;

	fmtstrinit(&f);
	fmtprint(&f, "window %d %d title=%q", k->winw, k->winh, k->title);
	if(k->themesrc != nil && !(standalone && k->themepath != nil))
		fmtprint(&f, " theme=%q", k->themesrc);
	fmtprint(&f, "\n");
	fmtnode(k, &f, k->root, 0, standalone);
	for(o=k->overlay; o!=nil; o=o->next)
		fmtnode(k, &f, o, 0, standalone);
	return fmtstrflush(&f);
}

void
kitattach(Kit *k)
{
	kthemeattach(k->theme);
	k->relayout = 1;
}
