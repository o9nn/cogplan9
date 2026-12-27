/*
 * Copyright (C) 2025-2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Plan9Cog main library implementation
 */

#include <u.h>
#include <libc.h>
#include <plan9cog.h>

static Plan9Cog *globalp9c;

Plan9Cog*
plan9coginit(void)
{
	Plan9Cog *p9c;
	
	p9c = mallocz(sizeof(Plan9Cog), 1);
	if(p9c == nil)
		return nil;
	
	/* Initialize AtomSpace */
	p9c->atomspace = atomspacecreate();
	if(p9c->atomspace == nil){
		free(p9c);
		return nil;
	}
	
	/* Initialize TLN */
	p9c->tln = tlninit(p9c->atomspace);
	if(p9c->tln == nil){
		atomspacefree(p9c->atomspace);
		free(p9c);
		return nil;
	}
	
	/* Initialize cognitive memory (stub) */
	p9c->cogmem = nil;
	
	p9c->initialized = 1;
	globalp9c = p9c;
	
	return p9c;
}

void
plan9cogfree(Plan9Cog *p9c)
{
	if(p9c == nil)
		return;
	
	lock(p9c);
	
	if(p9c->tln)
		tlnfree(p9c->tln);
	
	if(p9c->atomspace)
		atomspacefree(p9c->atomspace);
	
	if(p9c->cogmem)
		cogmemfree(p9c->cogmem);
	
	unlock(p9c);
	
	if(globalp9c == p9c)
		globalp9c = nil;
	
	free(p9c);
}

Plan9Cog*
plan9coginstance(void)
{
	if(globalp9c == nil)
		globalp9c = plan9coginit();
	return globalp9c;
}

void
coginfo(Plan9Cog *p9c, CogInfo *info)
{
	if(p9c == nil || info == nil)
		return;
	
	memset(info, 0, sizeof(CogInfo));
	strcpy(info->version, "Plan9Cog 0.1");
	info->uptime = 0; /* TODO */
	info->natoms = p9c->atomspace ? p9c->atomspace->natoms : 0;
	info->nrules = p9c->tln ? p9c->tln->nrules : 0;
	info->ninferences = p9c->tln ? p9c->tln->nderived : 0;
	info->cogmem = 0; /* TODO */
}

void
cogprint(char *fmt, ...)
{
	va_list arg;
	
	va_start(arg, fmt);
	vfprint(1, fmt, arg);
	va_end(arg);
}

void
cogdebug(int level, char *fmt, ...)
{
	va_list arg;
	char buf[1024];
	
	if(level > 0){
		va_start(arg, fmt);
		vsnprint(buf, sizeof(buf), fmt, arg);
		va_end(arg);
		fprint(2, "cogdebug[%d]: %s\n", level, buf);
	}
}

char*
cogatomstr(Atom *a)
{
	static char buf[256];
	
	if(a == nil)
		return "nil";
	
	if(a->name)
		snprint(buf, sizeof(buf), "Atom(%ld, %d, %s)", a->id, a->type, a->name);
	else
		snprint(buf, sizeof(buf), "Link(%ld, %d, %d)", a->id, a->type, a->noutgoing);
	
	return buf;
}

/* Format a Value as "(v1 v2 ...)"; "nil" for no value */
char*
cogvaluestr(Value *val)
{
	static char buf[256];
	char *s, *e;
	int i;

	if(val == nil)
		return "nil";

	s = buf;
	e = buf + sizeof(buf);
	s = seprint(s, e, "(");
	for(i = 0; i < val->n; i++)
		s = seprint(s, e, i > 0 ? " %g" : "%g", val->v[i]);
	seprint(s, e, ")");

	return buf;
}

/* Format an atom's whole value table as "key=(v1 ...) key=(...)" */
char*
cogvaluesstr(Atom *a)
{
	static char buf[512];
	AtomValue *v;
	char *s, *e;
	int i;

	buf[0] = '\0';
	if(a == nil)
		return buf;

	s = buf;
	e = buf + sizeof(buf);
	for(v = a->values; v != nil; v = v->next){
		if(v->key == nil || v->val == nil)
			continue;
		if(s != buf)
			s = seprint(s, e, " ");
		if(v->key->name != nil)
			s = seprint(s, e, "%s=(", v->key->name);
		else
			s = seprint(s, e, "#%ld=(", v->key->id);
		for(i = 0; i < v->val->n; i++)
			s = seprint(s, e, i > 0 ? " %g" : "%g", v->val->v[i]);
		s = seprint(s, e, ")");
	}

	return buf;
}

/* Cognitive Grip implementation */
CogGrip*
coggrip(int type, void *object)
{
	CogGrip *grip;
	
	grip = mallocz(sizeof(CogGrip), 1);
	if(grip == nil)
		return nil;
	
	grip->type = type;
	grip->object = object;
	grip->refcount = 1;
	
	return grip;
}

void
cogrelease(CogGrip *grip)
{
	if(grip == nil)
		return;
	
	lock(grip);
	grip->refcount--;
	if(grip->refcount <= 0){
		unlock(grip);
		free(grip);
		return;
	}
	unlock(grip);
}

void*
cogobject(CogGrip *grip)
{
	return grip ? grip->object : nil;
}

CogGrip*
cogretain(CogGrip *grip)
{
	if(grip == nil)
		return nil;
	
	lock(grip);
	grip->refcount++;
	unlock(grip);
	
	return grip;
}
