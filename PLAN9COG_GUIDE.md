# Plan9Cog AGI-OS Integration Guide

## Overview

Plan9Cog is an AGI-enabled extension of the Plan 9 operating system that integrates cognitive computing capabilities directly into the OS architecture. It provides a unified framework for artificial general intelligence research and development based on concepts from OpenCog Collection (OCC), HurdCog, and Cognumach.

## Architecture

Plan9Cog follows a three-layer architecture:

### Layer 1: Plan9 Kernel with Cognitive Extensions

The Plan9 kernel is extended with cognitive computing primitives:

- **Cognitive Memory Management**: Specialized memory regions for hypergraph operations
- **AtomSpace IPC**: Inter-process communication for cognitive operations
- **Cognitive VM Extensions**: Virtual memory optimizations for cognitive workloads

Headers: `/sys/include/plan9cog/cogvm.h`

### Layer 2: Cognitive Services

Core cognitive services implemented as libraries and file servers:

- **AtomSpace** (`libatomspace`): Hypergraph knowledge representation system
- **TLN** (`libtensorlogic`): Tensor Logic Networks, inference by tensor equations over weighted links
- **ECAN** (`libplan9cog`): Economic Attention Network for resource allocation
- **MachSpace**: Distributed hypergraph memory system
- **Cognitive File Server** (`cogfs`): 9P-based cognitive operations

Headers: `/sys/include/plan9cog/atomspace.h`, `/sys/include/plan9cog/tensorlogic.h`

### Layer 3: AGI Research Platform

High-level AGI research tools and utilities:

- **Tensor Logic**: Tensors, Einstein summation, embeddings and graphical models
- **Pattern Mining**: Learning patterns from system operation
- **Cognitive Fusion Reactor**: Distributed cognitive processing
- **Master Control Dashboard**: Real-time monitoring and control

Main header: `/sys/include/plan9cog.h`

## Building Plan9Cog

### Prerequisites

- Plan 9 4th Edition build environment
- Standard Plan 9 libraries

### Build Instructions

1. Navigate to the source directory:
```
cd /sys/src
```

2. Build the AtomSpace library:
```
cd libatomspace
mk install
```

3. Build the tensor logic (TLN) library:
```
cd ../libtensorlogic
mk install
```

4. Build the main Plan9Cog library:
```
cd ../libplan9cog
mk install
```

5. Build cognitive utilities:
```
cd ../cmd/cogctl
mk install
cd ../cogfs
mk install
```

### Quick Build

To build all Plan9Cog components:
```
cd /sys/src
for(lib in libatomspace libtensorlogic libplan9cog) {
    cd $lib
    mk install
    cd ..
}
cd cmd
for(cmd in cogctl cogfs) {
    cd $cmd
    mk install
    cd ..
}
```

## Using Plan9Cog

### Starting the Cognitive File Server

The cognitive file server (`cogfs`) exposes AtomSpace operations via the 9P protocol:

```
cogfs -m /mnt/cog
```

This mounts the cognitive file server at `/mnt/cog` with the following files:

- `atoms` - List all atoms
- `atomctl` - Control operations for atoms
- `tln` - Inference results
- `tlnctl` - Control inference
- `ecan` - ECAN attention allocation
- `ecanctl` - Control ECAN
- `pattern` - Pattern matching
- `stats` - System statistics
- `ctl` - General control

### Using the Cognitive Control Utility

The `cogctl` utility provides command-line access to cognitive operations:

#### Create an atom:
```
cogctl atom create 1 'concept:dog'
```

#### List all atoms:
```
cogctl atom list
```

#### Show atom information:
```
cogctl atom info 1
```

#### Run TLN forward chaining:
```
cogctl tln infer
```

#### Show TLN statistics:
```
cogctl tln stats
```

#### Update ECAN attention allocation:
```
cogctl ecan update
```

#### Show attentional focus:
```
cogctl ecan focus
```

#### Show system information:
```
cogctl info
```

## Programming with Plan9Cog

### Basic AtomSpace Operations

```c
#include <u.h>
#include <libc.h>
#include <plan9cog.h>

void
main(int argc, char **argv)
{
    Plan9Cog *p9c;
    Atom *a1, *a2, *link, *key;
    double v[3] = {0.1, 0.2, 0.3};
    Value *val;
    
    /* Initialize Plan9Cog */
    p9c = plan9coginit();
    if(p9c == nil)
        sysfatal("plan9coginit: %r");
    
    /* Create concept nodes */
    a1 = atomcreate(p9c->atomspace, ConceptNode, "cat");
    a2 = atomcreate(p9c->atomspace, ConceptNode, "animal");
    
    /* Create inheritance link */
    Atom *outgoing[2] = {a1, a2};
    link = linkcreate(p9c->atomspace, InheritanceLink, outgoing, 2);
    
    /* Store a Value (a vector of floats) on the link under a key atom */
    key = atomcreate(p9c->atomspace, PredicateNode, "my-key");
    val = valuenew(v, 3);
    atomsetvalue(link, key, val);	/* copies val */
    valuefree(val);
    
    /* Query and print */
    print("Created link: %s\n", cogatomstr(link));
    print("Value: %s\n", cogvaluestr(atomgetvalue(link, key)));
    
    plan9cogfree(p9c);
    exits(nil);
}
```

### TLN Inference

```c
#include <u.h>
#include <libc.h>
#include <plan9cog.h>

void
main(int argc, char **argv)
{
    Plan9Cog *p9c;
    AtomSpace *as;
    Atom *a, *b, *c, *ab, *bc, *key;
    Atom *outgoing[2];
    int n;
    
    p9c = plan9coginit();
    if(p9c == nil)
        sysfatal("plan9coginit: %r");
    as = p9c->atomspace;
    
    /* A chain of implications A -> B -> C */
    a = atomcreate(as, ConceptNode, "A");
    b = atomcreate(as, ConceptNode, "B");
    c = atomcreate(as, ConceptNode, "C");
    
    outgoing[0] = a;
    outgoing[1] = b;
    ab = linkcreate(as, ImplicationLink, outgoing, 2);
    outgoing[0] = b;
    outgoing[1] = c;
    bc = linkcreate(as, ImplicationLink, outgoing, 2);
    
    /* Each link carries one weight under the default key */
    key = tlnweightkey(as);
    atomsetweight(ab, key, 0.9);
    atomsetweight(bc, key, 0.85);
    
    /*
     * The built-in rule is the tensor equation
     *   Imp[x,z] = step(sum_y Imp[x,y] * Imp[y,z])
     * so forward chaining derives A -> C.
     */
    n = tlnforward(p9c->tln, 0);
    print("Derived %d links\n", n);
    print("A -> C: %g\n", tlnquery(p9c->tln, ImplicationLink, a, c));
    print("C -> A: %g (no link)\n", tlnquery(p9c->tln, ImplicationLink, c, a));
    
    plan9cogfree(p9c);
    exits(nil);
}
```

### ECAN Attention Allocation

```c
#include <u.h>
#include <libc.h>
#include <plan9cog.h>

void
main(int argc, char **argv)
{
    Plan9Cog *p9c;
    EcanNetwork *ecan;
    Atom *a;
    Atom **focus;
    int nfocus, i;
    AttentionValue av;
    
    p9c = plan9coginit();
    
    /* Create some atoms */
    a = atomcreate(p9c->atomspace, ConceptNode, "important");
    
    /* Set attention value */
    av.sti = 100;  /* High short-term importance */
    av.lti = 50;   /* Medium long-term importance */
    av.vlti = 10;  /* Low very-long-term importance */
    atomsetattention(a, av);
    
    /* Initialize ECAN */
    ecan = ecaninit(p9c->atomspace, 1000, 1000);
    
    /* Update attention allocation */
    ecanupdate(ecan);
    
    /* Get attentional focus */
    focus = ecanfocus(ecan, &nfocus);
    print("Attentional focus (%d atoms):\n", nfocus);
    for(i = 0; i < nfocus; i++){
        print("  %s  STI=%d\n", cogatomstr(focus[i]), focus[i]->av.sti);
    }
    
    ecanfree(ecan);
    plan9cogfree(p9c);
    exits(nil);
}
```

## API Reference

### AtomSpace API

- `AtomSpace* atomspacecreate(void)` - Create new AtomSpace
- `void atomspacefree(AtomSpace *as)` - Free AtomSpace
- `Atom* atomcreate(AtomSpace *as, int type, char *name)` - Create atom
- `Atom* linkcreate(AtomSpace *as, int type, Atom **outgoing, int n)` - Create link
- `Atom* atomfind(AtomSpace *as, ulong id)` - Find atom by ID
- `int atomdelete(AtomSpace *as, ulong id)` - Delete atom
- `Value* valuenew(double *v, int n)` - Create a Value (a vector of n floats, copied from v)
- `void valuefree(Value *val)` - Free a Value
- `int atomsetvalue(Atom *a, Atom *key, Value *val)` - Store a copy of val on the atom under key; nil removes the key
- `Value* atomgetvalue(Atom *a, Atom *key)` - Get the Value under key (nil if none; owned by the atom)
- `AttentionValue atomgetattention(Atom *a)` - Get attention value
- `void atomsetattention(Atom *a, AttentionValue av)` - Set attention value
- `Atom** atomquery(AtomSpace *as, AtomPredicate pred, void *arg, int *n)` - Query atoms
- `Atom** atomgetincoming(AtomSpace *as, Atom *a, int *n)` - Get incoming links
- `Atom** atommatch(AtomSpace *as, Pattern *pat, int *n)` - Pattern matching

### TLN API

Link weights:

- `Atom* tlnweightkey(AtomSpace *as)` - Find or create the default weight key, `(Predicate "weight")`, the key the cogfs `tln` file uses
- `double atomweight(Atom *a, Atom *key)` - Weight of a link: its one-float Value under key, 1.0 if it has none
- `int atomsetweight(Atom *a, Atom *key, double w)` - Set the weight of a link

AtomSpace <-> tensor bridge:

- `AtomIndex* atomindexbuild(AtomSpace *as)` - Number the atoms that relations are indexed by
- `TensorRelation* atomrelbuild(AtomSpace *as, AtomIndex *ix, int linktype, Atom *key)` - Relation tensor of a link type; entry [i,j] is the weight of the link from atom i to atom j
- `int atomrelstore(TensorRelation *rel, AtomSpace *as, AtomIndex *ix, int linktype, Atom *key, double threshold)` - Write entries above threshold back as links, raising the weight of a link that exists when the entry is greater; returns the number of links made or raised
- `Atom* atomrelfindlink(AtomSpace *as, int linktype, Atom *x, Atom *y)` - Find the link of a type from x to y

Inference:

- `TlnInference* tlninit(AtomSpace *as)` - Initialize TLN with transitivity of InheritanceLink and ImplicationLink, as `TensorClamp` rules: the sum of products of weights, kept between 0 and 1, as in the cogfs `tln`
- `void tlnfree(TlnInference *tln)` - Free TLN
- `TlnRule* tlnaddrule(TlnInference *tln, char *name, int head, int body0, int body1, int nonlin)` - Add the rule Head[x,z] = f(sum_y Body0[x,y] * Body1[y,z]), with f `TensorClamp` (the sum kept between 0 and 1), `TensorStep` (Boolean), `TensorSigmoid` (soft) or `TensorNoOp` (the raw sum)
- `int tlnforward(TlnInference *tln, int maxsteps)` - Forward chaining until no weight rises; returns the number of links made or raised
- `double tlnquery(TlnInference *tln, int linktype, Atom *x, Atom *y)` - Weight of the link from x to y, 0 if there is none

### ECAN API

- `EcanNetwork* ecaninit(AtomSpace *as, short totalsti, short totallti)` - Initialize ECAN
- `void ecanfree(EcanNetwork *ecan)` - Free ECAN
- `void ecanupdate(EcanNetwork *ecan)` - Update attention allocation
- `void ecanallocate(EcanNetwork *ecan, Atom *a, short sti)` - Allocate attention
- `void ecanspread(EcanNetwork *ecan, Atom *source)` - Spread attention
- `Atom** ecanfocus(EcanNetwork *ecan, int *n)` - Get attentional focus
- `void ecandecay(EcanNetwork *ecan, float rate)` - Apply attention decay

### Plan9Cog System API

- `Plan9Cog* plan9coginit(void)` - Initialize Plan9Cog
- `void plan9cogfree(Plan9Cog *p9c)` - Free Plan9Cog
- `Plan9Cog* plan9coginstance(void)` - Get global instance
- `void coginfo(Plan9Cog *p9c, CogInfo *info)` - Get system information
- `void cogprint(char *fmt, ...)` - Print cognitive information
- `void cogdebug(int level, char *fmt, ...)` - Debug output
- `char* cogatomstr(Atom *a)` - Convert atom to string
- `char* cogvaluestr(Value *val)` - Convert a Value to a string `(v1 v2 ...)`
- `char* cogvaluesstr(Atom *a)` - Convert all values of an atom to a string `key=(v1 ...) key=(...)`

## Examples

See `/sys/src/cmd/cogctl/cogctl.c` for comprehensive examples of using the Plan9Cog API.

## Distributed Cognitive Processing

### MachSpace

MachSpace provides distributed hypergraph memory:

```c
MachSpace *ms;
ms = machspaceinit(p9c->atomspace);
machspaceconnect(ms, "cpu1");
machspaceconnect(ms, "cpu2");
machspacesync(ms);
```

### Cognitive Fusion Reactor

The Cognitive Fusion Reactor enables distributed cognitive processing:

```c
CogFusionReactor *cfr;
cfr = cogreactorinit(p9c, 4);  /* 4 worker processes */
cogreactorsubmit(cfr, task);
result = cogreactorresult(cfr);
```

## Performance Considerations

- AtomSpace operations are thread-safe but lock-protected
- Large knowledge bases may require cognitive memory optimization
- ECAN attention decay should be tuned for workload
- Pattern matching complexity depends on pattern structure
- TLN forward chaining cost grows with the cube of the number of indexed atoms

## Troubleshooting

### Build Errors

- Ensure all libraries are built in order: libatomspace, libtensorlogic, libplan9cog
- Check that headers are installed in `/sys/include/plan9cog/`

### Runtime Errors

- Verify cogfs is running before accessing `/mnt/cog`
- Check memory limits for large AtomSpaces
- Use `cogctl info` to diagnose system state

## Future Enhancements

- Pattern mining implementation
- Natural language processing integration
- Distributed AtomSpace synchronization
- Real-time cognitive dashboard
- Neural network integration
- 64-bit support
- Hardware acceleration

## References

- OpenCog Collection: https://opencog.org
- Plan 9 from Bell Labs: http://plan9.bell-labs.com/plan9/
- Tensor Logic: https://tensor-logic.org
- Economic Attention Networks: ECAN papers by Ben Goertzel

## License

Plan9Cog is released under the same license as Plan 9 from Bell Labs.

## Authors

Plan9Cog integration based on the AGI-OS integration summary combining OCC, HurdCog, and Cognumach concepts adapted for Plan 9.
