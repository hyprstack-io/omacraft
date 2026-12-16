# REKTify, in OmaCraft

REKTify (the security checklist, hardening audit, network section and link
scanner) is part of OmaCraft. Its code lives here and in
`packaging/helpers/rektify/` (the administrator helper and its checks, and the
vendored link scanner). It started as the standalone REKTify 2 app, licensed
under the GNU GPL version 3 or later; its copyright holder, apxlnx, licenses
all of it to OmaCraft under the MIT licence, OmaCraft's own (see `LICENSE`
at the top of OmaCraft), so OmaCraft as a whole stays MIT.

Third-party parts keep their own licences, listed in `THIRD-PARTY-NOTICES.md`:
`rk_theme.h`/`rk_theme.cpp` are adapted from Omacut (MIT, Copyright (c) David
Heinemeier Hansson), and the Wazuh kit in `packaging/wazuh/` comes
from wazuh-docker under the GPL version 2 (its `LICENSE` is beside it).
