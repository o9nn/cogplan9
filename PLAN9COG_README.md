# Plan9Cog - AGI-enabled Plan 9 Operating System

Plan9Cog is an extension of Plan 9 4th Edition that integrates artificial general intelligence (AGI) capabilities directly into the operating system. It combines concepts from OpenCog Collection (OCC), HurdCog, and Cognumach to create a unified cognitive computing platform.

## Features

### Cognitive Computing Core

- **AtomSpace**: Hypergraph-based knowledge representation system
- **TLN (Tensor Logic Networks)**: Inference by tensor equations over weighted links
- **ECAN (Economic Attention Network)**: Resource allocation and attention management
- **Pattern Matching**: Query and match complex graph patterns

### Distributed Cognitive Processing

- **MachSpace**: Distributed hypergraph memory system
- **Cognitive Fusion Reactor**: Multi-process cognitive task processing
- **Cognitive File Server**: 9P-based access to cognitive operations
- **Cognitive IPC**: Inter-process communication for cognitive operations

### Tools and Utilities

- **cogfs**: Cognitive file server exposing AtomSpace via 9P
- **cogctl**: Command-line cognitive system control utility
- **Cognitive Dashboard**: Real-time monitoring (planned)

## Quick Start

### Building

Build all Plan9Cog components:

```bash
cd /sys/src
# Build libraries
cd libatomspace && mk install && cd ..
cd libtensorlogic && mk install && cd ..
cd libplan9cog && mk install && cd ..

# Build commands
cd cmd/cogctl && mk install && cd ../..
cd cmd/cogfs && mk install && cd ../..
```

### Running

Start the cognitive file server:

```bash
cogfs -m /mnt/cog
```

Use the control utility:

```bash
# Show system information
cogctl info

# Create an atom
cogctl atom create 1 'concept:human'

# List all atoms
cogctl atom list

# Update attention allocation
cogctl ecan update

# Show attentional focus
cogctl ecan focus
```

## Programming Example

```c
#include <u.h>
#include <libc.h>
#include <plan9cog.h>

void
main(int argc, char **argv)
{
    Plan9Cog *p9c;
    Atom *cat, *animal, *inheritance, *key;
    
    /* Initialize Plan9Cog system */
    p9c = plan9coginit();
    if(p9c == nil)
        sysfatal("plan9coginit: %r");
    
    /* Create knowledge: Cat is an Animal */
    cat = atomcreate(p9c->atomspace, ConceptNode, "cat");
    animal = atomcreate(p9c->atomspace, ConceptNode, "animal");
    
    Atom *outgoing[2] = {cat, animal};
    inheritance = linkcreate(p9c->atomspace, InheritanceLink, outgoing, 2);
    
    /* Give the link a weight of 0.9 under the default TLN key */
    key = tlnweightkey(p9c->atomspace);
    atomsetweight(inheritance, key, 0.9);
    
    print("Created: %s with %s\n", 
          cogatomstr(inheritance), 
          cogvaluesstr(inheritance));
    
    /* Clean up */
    plan9cogfree(p9c);
    exits(nil);
}
```

Compile and link:

```bash
8c -FTVw myprogram.c
8l -o myprogram myprogram.8 -lplan9cog -ltensorlogic -latomspace
```

## Architecture

Plan9Cog follows a layered architecture:

```
┌─────────────────────────────────────────────────┐
│  AGI Research Platform                           │
│  (Tensor Logic, Pattern Mining, Dashboard)      │
├─────────────────────────────────────────────────┤
│  Cognitive Services                              │
│  (AtomSpace, TLN, ECAN, MachSpace, cogfs)       │
├─────────────────────────────────────────────────┤
│  Plan9 Kernel with Cognitive Extensions          │
│  (Cognitive VM, AtomSpace IPC, Memory Mgmt)     │
├─────────────────────────────────────────────────┤
│  Plan 9 Kernel                                   │
└─────────────────────────────────────────────────┘
```

## Components

### Libraries

- **libatomspace** (`/sys/src/libatomspace`): Core AtomSpace implementation
- **libtensorlogic** (`/sys/src/libtensorlogic`): Tensors and Tensor Logic Networks
- **libplan9cog** (`/sys/src/libplan9cog`): Main Plan9Cog library with ECAN, MachSpace, and system integration

### Commands

- **cogfs** (`/sys/src/cmd/cogfs`): Cognitive file server
- **cogctl** (`/sys/src/cmd/cogctl`): Cognitive control utility

### Headers

- `/sys/include/plan9cog.h` - Main Plan9Cog header
- `/sys/include/plan9cog/atomspace.h` - AtomSpace API
- `/sys/include/plan9cog/tensorlogic.h` - Tensor and TLN API
- `/sys/include/plan9cog/cogvm.h` - Cognitive VM extensions

## Documentation

- **PLAN9COG_GUIDE.md**: Complete integration guide with API reference and examples
- **README**: This file (quick start and overview)

## Key Concepts

### AtomSpace

A hypergraph-based knowledge representation where:
- **Nodes**: Represent concepts (ConceptNode, PredicateNode, etc.)
- **Links**: Represent relationships (InheritanceLink, SimilarityLink, etc.)
- **Values**: A key -> vector-of-floats table on every atom
- **Attention Values**: Short-term, long-term, and very-long-term importance

### TLN (Tensor Logic Networks)

Inference by tensor equations:
- **Relations**: A link type is a tensor indexed by atoms; entry [i,j] is the weight of the link from atom i to atom j
- **Weights**: One float per link, stored as a Value under a key atom; a link without one weighs 1
- **Rules**: Head[x,z] = f(sum_y Body0[x,y] * Body1[y,z]), with f a step, a sigmoid or nothing
- **Forward chaining**: Evaluate every rule and write each new entry back as a link
- **Built-in rules**: Transitivity of InheritanceLink and ImplicationLink

### ECAN (Economic Attention Network)

Attention allocation system:
- **STI (Short-Term Importance)**: Immediate relevance
- **LTI (Long-Term Importance)**: Persistent significance
- **Attentional Focus**: Top N atoms by STI
- **Attention Spreading**: Propagate importance through graph
- **Attention Decay**: Gradual importance reduction

## Use Cases

### Knowledge Representation

Build semantic networks representing domain knowledge:

```bash
cogctl atom create 1 'person:john'
cogctl atom create 1 'person:mary'
cogctl atom create 1 'relation:knows'
# Create EvaluationLink for "John knows Mary"
```

### Weighted Reasoning

Derive new links from weighted ones by forward chaining:

```c
/* Given: Cat→Animal (0.9), Animal→LivingThing (0.95) */
/* Derive: Cat→LivingThing by the transitivity rule */
atomsetweight(cat_animal, key, 0.9);
atomsetweight(animal_living, key, 0.95);
n = tlnforward(p9c->tln, 0);
w = tlnquery(p9c->tln, InheritanceLink, cat, living);
```

### Attention Management

Prioritize important knowledge for processing:

```bash
cogctl ecan update    # Update attention allocation
cogctl ecan focus     # Show most important atoms
```

### Distributed Knowledge

Share knowledge across multiple systems:

```c
MachSpace *ms = machspaceinit(atomspace);
machspaceconnect(ms, "cpu1");
machspaceconnect(ms, "cpu2");
```

## Performance

- AtomSpace scales to millions of atoms
- TLN forward chaining is one tensor join per rule and step
- ECAN attention allocation is O(n log n) for sorting
- Pattern matching uses efficient graph traversal
- Thread-safe operations with fine-grained locking

## Compatibility

- Plan 9 4th Edition base system
- Works on 386, amd64, arm, and other Plan 9 architectures
- Integrates with standard Plan 9 services
- Compatible with 9P file protocol
- Can be used from Plan 9 C and rc shell

## Future Directions

1. **Natural Language Processing**: Integrate Link Grammar and Relex
2. **Pattern Mining**: Learn patterns from system operation
3. **Neural Networks**: Add sub-symbolic learning
4. **Distributed Synchronization**: Real-time AtomSpace replication
5. **Cognitive Dashboard**: Web-based monitoring interface
6. **Hardware Acceleration**: GPU support for large-scale inference
7. **Bootable System**: ISO image with full AGI OS

## Contributing

Plan9Cog is part of the broader AGI-OS project integrating cognitive computing into operating systems. Contributions welcome in:

- Additional TLN rules and nonlinearities
- Pattern mining algorithms
- Natural language integration
- Performance optimization
- Documentation and examples
- Testing and validation

## Related Projects

- **OpenCog Collection (OCC)**: Original AGI framework
- **HurdCog**: Cognitive operating system on GNU Hurd
- **Cognumach**: Cognitive extensions to Mach microkernel
- **Plan 9**: Distributed operating system from Bell Labs

## License

Plan9Cog inherits the Plan 9 Foundation license. See LICENSE file.

## References

- Plan 9 Documentation: http://plan9.bell-labs.com/sys/doc/
- OpenCog: https://opencog.org
- Tensor Logic: https://tensor-logic.org
- AtomSpace: OpenCog AtomSpace documentation

## Contact

For questions, issues, or contributions, please refer to the project repository.

---

**Plan9Cog**: Bringing Artificial General Intelligence to Plan 9
