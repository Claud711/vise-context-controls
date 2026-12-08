# vise-ctx - notice and additional terms

vise-ctx, Copyright (C) 2026 Claud711 - https://github.com/Claud711/vise-context-controls

vise-ctx is free software under the GNU General Public License, version 3 or (at your option)
any later version (see `LICENSE`). It comes with NO WARRANTY.

## Additional terms (GPL-3.0 section 7)

The following terms apply to the material Claud711 added to this work, as section 7 of the
GPL-3.0 allows:

1. **Attribution (7b).** Any copy or modified version you distribute, in source or binary form,
   must keep:
   - the credit line `vise-ctx by Claud711 - https://github.com/Claud711/vise-context-controls`
     in its README or description, wherever the plugin is offered for download;
   - the copyright and licence lines at the top of the source files;
   - the credit the plugin writes to `vise.log` at startup, the origin marker
     (`vise_ctx_origin`) and the version information in the `.asi` file.
2. **No misrepresentation of origin (7c).** A modified version must be clearly marked as
   changed, with a different name or version, and must not be presented as the original or
   as made or endorsed by Claud711.

## Selling

The GPL-3.0 does not allow forbidding sale. Anyone who sells or otherwise distributes this
plugin must also give the complete source code under the same licence. Every recipient may then
share it for free.

## Third-party material

- Mouse-and-keyboard rules (bindings format, layers, sprint and key modes) follow the VIctory
  larp build's code, based on cnf larp (GPL-3.0), and larp-dilih's `controls.ini` (GPL-3.0).
- The virtual controller bridges come from VISE's `vise-mnk` (MIT, https://github.com/letilav0/VISE)
  and are compiled in from a VISE checkout.

## Recognising a copy

Every build contains the string
`vise-ctx-origin:74f7bba0-08d8-4cc8-b57e-cd0e3c28f298`. To check a `.asi` you were given:
`findstr /c:"vise-ctx-origin" vise-ctx.asi` (Windows), or open its Properties > Details.
