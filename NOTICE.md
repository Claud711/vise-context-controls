# vise-ctx - Notice and Additional Terms

vise-ctx, Copyright (C) 2026 Claud711 - https://github.com/Claud711/vise-context-controls

vise-ctx is free software licensed under the GNU General Public License, version 3 or (at your
option) any later version (see `LICENSE`). It comes with NO WARRANTY.

## Additional terms (GPL-3.0 section 7)

As permitted under section 7 of the GPL-3.0, the following terms apply to the material added
to this work by Claud711:

1. **Attribution (7b).** Any copy or modified version that you distribute, in source or binary
   form, must retain:
   - the credit line `vise-ctx by Claud711 - https://github.com/Claud711/vise-context-controls`
     in its README or description, wherever the plugin is offered for download;
   - the copyright and licence notices at the top of the source files; and
   - the credit written by the plugin to `vise.log` at startup, the origin marker
     (`vise_ctx_origin`), and the version information in the `.asi` file.
2. **No misrepresentation of origin (7c).** Any modified version must be clearly marked as
   changed, carry a different name or version, and not be presented as the original or as
   made or endorsed by Claud711.

## Selling

The GPL-3.0 does not permit prohibiting commercial sale. However, anyone who sells or otherwise
distributes this plugin must also provide the complete corresponding source code under the same
licence, and every recipient is then free to redistribute it at no charge.

## Third-party material

- The mouse-and-keyboard rules (bindings format, layers, sprint, and key modes) follow the code
  from the VIctory larp build, based on cnf larp (GPL-3.0), and larp-dilih's `controls.ini`
  (GPL-3.0).
- The virtual controller bridges come from VISE's `vise-mnk` (MIT, https://github.com/letilav0/VISE)
  and are compiled in from a VISE checkout.

## Recognising a copy

Every build embeds the string `vise-ctx-origin:74f7bba0-08d8-4cc8-b57e-cd0e3c28f298`. To check
an `.asi` file you received, run `findstr /c:"vise-ctx-origin" vise-ctx.asi` on Windows, or
open the file's Properties > Details.
