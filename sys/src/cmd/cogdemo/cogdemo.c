/*
 * Copyright (C) 2025-2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * cogdemo - Plan9Cog demonstration program
 * Shows basic AtomSpace, TLN, and ECAN operations
 */

#include <u.h>
#include <libc.h>
#include <bio.h>
#include <plan9cog.h>

void
demo_atomspace(Plan9Cog *p9c)
{
	Atom *cat, *animal, *mammal;
	Atom *cat_animal, *mammal_animal;
	Atom *outgoing[2];
	Atom *key;
	
	print("\n=== AtomSpace Demo ===\n\n");
	
	/* Create concept nodes */
	cat = atomcreate(p9c->atomspace, ConceptNode, "cat");
	animal = atomcreate(p9c->atomspace, ConceptNode, "animal");
	mammal = atomcreate(p9c->atomspace, ConceptNode, "mammal");
	
	print("Created atoms:\n");
	print("  %s\n", cogatomstr(cat));
	print("  %s\n", cogatomstr(animal));
	print("  %s\n", cogatomstr(mammal));
	
	/* Create inheritance links */
	outgoing[0] = cat;
	outgoing[1] = animal;
	cat_animal = linkcreate(p9c->atomspace, InheritanceLink, outgoing, 2);
	
	outgoing[0] = mammal;
	outgoing[1] = animal;
	mammal_animal = linkcreate(p9c->atomspace, InheritanceLink, outgoing, 2);
	
	/* Give each link a weight: a one-float Value under the weight key */
	key = tlnweightkey(p9c->atomspace);
	atomsetweight(cat_animal, key, 0.9);
	atomsetweight(mammal_animal, key, 0.95);
	
	print("\nCreated inheritance links:\n");
	print("  %s  %s\n", cogatomstr(cat_animal), cogvaluesstr(cat_animal));
	print("  %s  %s\n", cogatomstr(mammal_animal), cogvaluesstr(mammal_animal));
	
	print("\nTotal atoms in AtomSpace: %d\n", p9c->atomspace->natoms);
}

void
demo_tln(Plan9Cog *p9c)
{
	AtomSpace *as;
	TlnInference *tln;
	Atom *a, *b, *c, *d;
	Atom *outgoing[2];
	Atom *ab, *bc, *cd;
	Atom *key;
	int n;
	
	print("\n=== TLN Demo ===\n\n");
	
	as = p9c->atomspace;
	tln = p9c->tln;
	
	/* A chain of implications A -> B -> C -> D, each with one weight */
	a = atomcreate(as, ConceptNode, "A");
	b = atomcreate(as, ConceptNode, "B");
	c = atomcreate(as, ConceptNode, "C");
	d = atomcreate(as, ConceptNode, "D");
	
	outgoing[0] = a;
	outgoing[1] = b;
	ab = linkcreate(as, ImplicationLink, outgoing, 2);
	outgoing[0] = b;
	outgoing[1] = c;
	bc = linkcreate(as, ImplicationLink, outgoing, 2);
	outgoing[0] = c;
	outgoing[1] = d;
	cd = linkcreate(as, ImplicationLink, outgoing, 2);
	
	key = tlnweightkey(as);
	atomsetweight(ab, key, 0.9);
	atomsetweight(bc, key, 0.85);
	atomsetweight(cd, key, 0.8);
	
	print("Given:\n");
	print("  A -> B: %g\n", tlnquery(tln, ImplicationLink, a, b));
	print("  B -> C: %g\n", tlnquery(tln, ImplicationLink, b, c));
	print("  C -> D: %g\n", tlnquery(tln, ImplicationLink, c, d));
	
	/*
	 * The built-in rule is the tensor equation
	 *	Imp[x,z] = step(sum_y Imp[x,y] * Imp[y,z])
	 * so forward chaining derives the transitive closure.
	 */
	n = tlnforward(tln, 0);
	print("\nForward chaining derived %d links:\n", n);
	print("  A -> C: %g\n", tlnquery(tln, ImplicationLink, a, c));
	print("  B -> D: %g\n", tlnquery(tln, ImplicationLink, b, d));
	print("  A -> D: %g\n", tlnquery(tln, ImplicationLink, a, d));
	print("  D -> A: %g (no link)\n", tlnquery(tln, ImplicationLink, d, a));
}

void
demo_ecan(Plan9Cog *p9c)
{
	EcanNetwork *ecan;
	Atom *a1, *a2, *a3, *a4;
	AttentionValue av;
	Atom **focus;
	int nfocus, i;
	
	print("\n=== ECAN Demo ===\n\n");
	
	/* Create some atoms with varying importance */
	a1 = atomcreate(p9c->atomspace, ConceptNode, "urgent_task");
	a2 = atomcreate(p9c->atomspace, ConceptNode, "normal_task");
	a3 = atomcreate(p9c->atomspace, ConceptNode, "low_priority_task");
	a4 = atomcreate(p9c->atomspace, ConceptNode, "background_task");
	
	/* Assign attention values */
	av.sti = 100;
	av.lti = 50;
	av.vlti = 20;
	atomsetattention(a1, av);
	
	av.sti = 60;
	av.lti = 40;
	av.vlti = 15;
	atomsetattention(a2, av);
	
	av.sti = 30;
	av.lti = 20;
	av.vlti = 10;
	atomsetattention(a3, av);
	
	av.sti = 10;
	av.lti = 10;
	av.vlti = 5;
	atomsetattention(a4, av);
	
	print("Assigned attention values:\n");
	print("  %s  STI=%d LTI=%d\n", cogatomstr(a1), a1->av.sti, a1->av.lti);
	print("  %s  STI=%d LTI=%d\n", cogatomstr(a2), a2->av.sti, a2->av.lti);
	print("  %s  STI=%d LTI=%d\n", cogatomstr(a3), a3->av.sti, a3->av.lti);
	print("  %s  STI=%d LTI=%d\n", cogatomstr(a4), a4->av.sti, a4->av.lti);
	
	/* Initialize ECAN with total attention funds */
	ecan = ecaninit(p9c->atomspace, 1000, 1000);
	if(ecan == nil)
		sysfatal("ecaninit: %r");
	
	/* Update attention allocation */
	ecanupdate(ecan);
	
	/* Get attentional focus */
	focus = ecanfocus(ecan, &nfocus);
	
	print("\nAttentional Focus (top %d atoms):\n", nfocus);
	for(i = 0; i < nfocus && i < 10; i++){
		print("  %d. %s  STI=%d\n", i+1, cogatomstr(focus[i]), focus[i]->av.sti);
	}
	
	/* Spread attention from high-importance atom */
	print("\nSpreading attention from: %s\n", cogatomstr(a1));
	ecanspread(ecan, a1);
	
	/* Apply attention decay */
	print("\nApplying 10%% attention decay...\n");
	ecandecay(ecan, 0.1);
	
	/* Update and show new focus */
	ecanupdate(ecan);
	focus = ecanfocus(ecan, &nfocus);
	
	print("Attentional Focus after decay:\n");
	for(i = 0; i < nfocus && i < 10; i++){
		print("  %d. %s  STI=%d\n", i+1, cogatomstr(focus[i]), focus[i]->av.sti);
	}
	
	ecanfree(ecan);
}

void
demo_system(Plan9Cog *p9c)
{
	CogInfo info;
	
	print("\n=== System Information ===\n\n");
	
	coginfo(p9c, &info);
	
	print("Version: %s\n", info.version);
	print("Uptime: %ld seconds\n", info.uptime);
	print("Total atoms: %ld\n", info.natoms);
	print("Total rules: %ld\n", info.nrules);
	print("Total inferences: %ld\n", info.ninferences);
	print("Cognitive memory: %ld bytes\n", info.cogmem);
}

void
usage(void)
{
	fprint(2, "usage: cogdemo [-a] [-t] [-e] [-s]\n");
	fprint(2, "  -a  Run AtomSpace demo\n");
	fprint(2, "  -t  Run TLN demo\n");
	fprint(2, "  -e  Run ECAN demo\n");
	fprint(2, "  -s  Show system information\n");
	fprint(2, "  (no options: run all demos)\n");
	exits("usage");
}

void
main(int argc, char **argv)
{
	Plan9Cog *p9c;
	int run_atomspace, run_tln, run_ecan, run_system;
	int any_specified;
	
	run_atomspace = 0;
	run_tln = 0;
	run_ecan = 0;
	run_system = 0;
	
	ARGBEGIN{
	case 'a':
		run_atomspace = 1;
		break;
	case 't':
		run_tln = 1;
		break;
	case 'e':
		run_ecan = 1;
		break;
	case 's':
		run_system = 1;
		break;
	default:
		usage();
	}ARGEND
	
	any_specified = run_atomspace || run_tln || run_ecan || run_system;
	
	/* If no options specified, run all demos */
	if(!any_specified){
		run_atomspace = 1;
		run_tln = 1;
		run_ecan = 1;
		run_system = 1;
	}
	
	print("Plan9Cog Demonstration Program\n");
	print("===============================\n");
	
	/* Initialize Plan9Cog */
	p9c = plan9coginit();
	if(p9c == nil)
		sysfatal("plan9coginit: %r");
	
	/* Run selected demos */
	if(run_atomspace)
		demo_atomspace(p9c);
	
	if(run_tln)
		demo_tln(p9c);
	
	if(run_ecan)
		demo_ecan(p9c);
	
	if(run_system)
		demo_system(p9c);
	
	print("\n=== Demo Complete ===\n");
	
	/* Clean up */
	plan9cogfree(p9c);
	exits(nil);
}
