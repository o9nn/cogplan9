# Licensing

This repository holds two kinds of work under different licences.

**The original system** (Plan 9 from Bell Labs) stays under its own
licences, which this file does not change: see [LICENSE](LICENSE), [NOTICE](NOTICE) and the notices beside
individual programs.

**The parts added for OpenCog** are Copyright (C) 2026 and earlier years
by OpenCog Foundation and are free software under the GNU Affero General
Public License, version 3 or (at your option) any later version
(`AGPL-3.0-or-later`; text in [LICENSE.agpl](LICENSE.agpl)). They come
with no warranty. Source files say so in an `SPDX-License-Identifier`
line; for files without one (documents, manual pages, sample and test
data), this list applies:

- `p9kit/`, `p9studio/`
- `sys/src/9/port/cog*.c`, `devcog*.c`, `syscog.c`
- `sys/src/libatomspace/`, `libplan9cog/`, `libtensorlogic/`
- `sys/src/cmd/cogctl/`, `cogdemo/`, `cogfs/`, `cogkernel/`, `cogproctest/`, `opencog/`, `psifs/`, `temporalfs/`
- `sys/include/plan9cog.h`, `sys/include/plan9cog/`
- `sys/man/1/cog*`, `sys/man/2/plan9cog`
- `sys/src/test/`, `tests/`, and `run_tests.sh` and `test-*` at the top
- the OpenCog and Plan9Cog documents at the top level

**Not covered**, though added since:

- `include/cog/`, `test/`, `CMakeLists.txt`, `web/`, `vm/`, `README.md`: the `cog` C++ library and its site, MIT
- `sys/src/9/pc/pccog`: a kernel configuration made from Plan 9's own, under Plan 9's licence
- `.github/`, `.devcontainer/` and editor settings

Changes made inside files of the original system keep that file's
licence. The permissive licences used there allow combining the two, but
a program or kernel built with any of the AGPL parts is a combined work:
when it is distributed, or used by others over a network, all of it has
to be offered with its source under terms the AGPL allows. A build
without those parts is not affected.
