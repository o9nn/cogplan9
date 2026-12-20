# Plan9Cog Development Environment Architecture

## High-Level Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                    GitHub Repository                             │
│                     cogpy/cogplan9                               │
│                                                                  │
│  ┌────────────────┐  ┌──────────────────┐  ┌─────────────────┐ │
│  │ Source Code    │  │ Dev Container    │  │ GitHub Actions  │ │
│  │ (Plan 9 + AGI) │  │ Configuration    │  │ Workflows       │ │
│  └────────────────┘  └──────────────────┘  └─────────────────┘ │
└──────────────────────────────┬──────────────────────────────────┘
                               │
              ┌────────────────┼────────────────┐
              │                │                │
              ▼                ▼                ▼
      ┌──────────────┐  ┌──────────────┐  ┌──────────────┐
      │   GitHub     │  │    Local     │  │   GitHub     │
      │  Codespaces  │  │     Dev      │  │   Actions    │
      │   (Cloud)    │  │  Container   │  │   Runner     │
      └──────┬───────┘  └──────┬───────┘  └──────┬───────┘
             │                 │                  │
             └─────────────────┴──────────────────┘
                               │
                    ┌──────────▼──────────┐
                    │   Docker Container  │
                    │  ┌────────────────┐ │
                    │  │ Ubuntu 22.04   │ │
                    │  ├────────────────┤ │
                    │  │ plan9port      │ │
                    │  │ - mk, 9c, rc   │ │
                    │  │ - acme, tools  │ │
                    │  ├────────────────┤ │
                    │  │ Dev Tools      │ │
                    │  │ - gcc, gdb     │ │
                    │  │ - git, gh      │ │
                    │  │ - VS Code ext  │ │
                    │  └────────────────┘ │
                    └─────────────────────┘
```

## Component Interaction

```
Developer
    │
    ├─── Opens in Codespace ──────────┐
    │                                  │
    ├─── Opens in VS Code (local) ────┤
    │                                  │
    └─── Pushes code ─────────────────┤
                                       │
                                       ▼
                            ┌──────────────────┐
                            │  Dev Container   │
                            │                  │
                            │  Environment:    │
                            │  PLAN9=/usr/...  │
                            │  PATH=...        │
                            │                  │
                            │  Tools:          │
                            │  • mk            │
                            │  • 9c, 9l        │
                            │  • rc            │
                            │  • git           │
                            └────────┬─────────┘
                                     │
                    ┌────────────────┼────────────────┐
                    │                │                │
                    ▼                ▼                ▼
            ┌──────────────┐  ┌──────────────┐  ┌──────────────┐
            │   Build      │  │    Test      │  │     Run      │
            │   with mk    │  │   Scripts    │  │     Code     │
            └──────────────┘  └──────────────┘  └──────────────┘
```

## File Structure Map

```
cogplan9/
│
├── .devcontainer/              ← Container Configuration
│   ├── Dockerfile              ← Image definition
│   ├── devcontainer.json       ← VS Code config
│   ├── devcontainer.jsonc      ← Documented config
│   └── README.md               ← Container docs
│
├── .github/
│   └── workflows/              ← CI/CD Automation
│       ├── ci.yml              ← Test & build
│       └── codespaces.yml      ← Prebuild
│
├── sys/src/                    ← Plan9Cog Source
│   ├── libatomspace/           ← AtomSpace lib
│   ├── libtensorlogic/         ← TLN lib
│   ├── libplan9cog/            ← Main lib
│   └── cmd/                    ← Commands
│       ├── cogctl/             ← CLI tool
│       ├── cogfs/              ← File server
│       └── cogdemo/            ← Demo
│
├── DEVELOPMENT.md              ← Full dev guide
├── PLAN9_DEVENV_GUIDE.md      ← Technical analysis
├── QUICKSTART.md               ← Quick reference
├── .editorconfig               ← Code style
└── .gitignore                  ← Ignore rules
```

## Development Flow

```
┌──────────────────────────────────────────────────────────────┐
│ 1. Start Environment                                          │
│    • Open Codespace, or                                      │
│    • Open in local Dev Container                             │
└────────────────┬─────────────────────────────────────────────┘
                 │
                 ▼
┌──────────────────────────────────────────────────────────────┐
│ 2. Container Builds (first time only)                        │
│    • Pull Ubuntu 22.04                                       │
│    • Install dependencies                                    │
│    • Clone & build plan9port (~5-10 min)                    │
│    • Configure environment                                   │
└────────────────┬─────────────────────────────────────────────┘
                 │
                 ▼
┌──────────────────────────────────────────────────────────────┐
│ 3. Development Ready                                          │
│    • Plan 9 tools available                                  │
│    • VS Code configured                                      │
│    • Git ready                                               │
└────────────────┬─────────────────────────────────────────────┘
                 │
                 ▼
┌──────────────────────────────────────────────────────────────┐
│ 4. Code → Build → Test Cycle                                 │
│    • Edit files in VS Code                                   │
│    • Build: cd lib && mk install                             │
│    • Test: ./test-plan9cog.sh                                │
│    • Iterate                                                 │
└────────────────┬─────────────────────────────────────────────┘
                 │
                 ▼
┌──────────────────────────────────────────────────────────────┐
│ 5. Commit & Push                                             │
│    • git commit -m "..."                                     │
│    • git push                                                │
└────────────────┬─────────────────────────────────────────────┘
                 │
                 ▼
┌──────────────────────────────────────────────────────────────┐
│ 6. CI/CD Runs Automatically                                  │
│    • GitHub Actions triggered                                │
│    • Tests run in container                                  │
│    • Results reported                                        │
└──────────────────────────────────────────────────────────────┘
```

## Comparison Matrix

```
╔═══════════════════╦════════════╦═══════════╦══════════════╗
║ Feature           ║ Codespaces ║ Local Dev ║ GitHub       ║
║                   ║            ║ Container ║ Actions      ║
╠═══════════════════╬════════════╬═══════════╬══════════════╣
║ Setup Time        ║ 0 minutes  ║ 5 minutes ║ N/A          ║
╠═══════════════════╬════════════╬═══════════╬══════════════╣
║ First Build       ║ 5-10 min   ║ 10-15 min ║ 5-10 min     ║
╠═══════════════════╬════════════╬═══════════╬══════════════╣
║ Subsequent Starts ║ 30 sec     ║ 10 sec    ║ N/A          ║
╠═══════════════════╬════════════╬═══════════╬══════════════╣
║ Requires          ║ Browser    ║ Docker +  ║ Push to      ║
║                   ║            ║ VS Code   ║ GitHub       ║
╠═══════════════════╬════════════╬═══════════╬══════════════╣
║ Works Offline     ║ No         ║ Yes       ║ No           ║
╠═══════════════════╬════════════╬═══════════╬══════════════╣
║ Cost              ║ Free tier  ║ Free      ║ Free         ║
║                   ║ + usage    ║           ║ (public)     ║
╠═══════════════════╬════════════╬═══════════╬══════════════╣
║ Best For          ║ Quick      ║ Daily     ║ Automated    ║
║                   ║ start      ║ dev work  ║ testing      ║
╚═══════════════════╩════════════╩═══════════╩══════════════╝
```

## Technology Stack

```
┌─────────────────────────────────────────────┐
│          Application Layer                   │
│  ┌──────────────────────────────────────┐   │
│  │       Plan9Cog Components            │   │
│  │(libatomspace, libtensorlogic, cogctl)│   │
│  └──────────────────────────────────────┘   │
└───────────────────┬─────────────────────────┘
                    │
┌───────────────────▼─────────────────────────┐
│         Plan 9 Tools Layer                   │
│  ┌──────────────────────────────────────┐   │
│  │        plan9port (9fans)             │   │
│  │   mk, 9c, 9l, rc, acme, lib9        │   │
│  └──────────────────────────────────────┘   │
└───────────────────┬─────────────────────────┘
                    │
┌───────────────────▼─────────────────────────┐
│          System Layer                        │
│  ┌──────────────────────────────────────┐   │
│  │      Ubuntu 22.04 LTS                │   │
│  │   gcc, git, standard utilities       │   │
│  └──────────────────────────────────────┘   │
└───────────────────┬─────────────────────────┘
                    │
┌───────────────────▼─────────────────────────┐
│       Container Runtime                      │
│  ┌──────────────────────────────────────┐   │
│  │          Docker Engine               │   │
│  └──────────────────────────────────────┘   │
└───────────────────┬─────────────────────────┘
                    │
┌───────────────────▼─────────────────────────┐
│          Infrastructure                      │
│  ┌──────────────────────────────────────┐   │
│  │  GitHub Codespaces / Local Machine   │   │
│  └──────────────────────────────────────┘   │
└─────────────────────────────────────────────┘
```

## Why This Architecture?

### ✅ Benefits

1. **Consistency**: Same environment everywhere (local, cloud, CI)
2. **Reproducibility**: Container = exact dependencies
3. **Portability**: Works on Windows, Mac, Linux
4. **Speed**: Prebuilds make Codespaces start in ~30 seconds
5. **Simplicity**: One-click to start developing
6. **Integration**: Git, GitHub, VS Code work seamlessly
7. **Automation**: CI/CD runs automatically

### ❌ Alternatives Rejected

- **Native Plan 9**: Too hard to set up, poor Git integration
- **Custom GitHub App**: Unnecessary, VS Code already works
- **Custom runner**: Overkill, dev container sufficient
- **Manual setup only**: Inconsistent, hard to onboard

### 🎯 Result

A practical, modern development environment for Plan 9 software that combines:
- Plan 9 tools and philosophy
- Modern development workflow
- Cloud and local options
- Automated testing
- Easy collaboration

---

See DEVELOPMENT.md for detailed usage guide.
