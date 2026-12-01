# Third-party notices

The Vacuum builds two pieces of third-party work into `the-vacuum.scr`: the volk Vulkan loader
and a NASA/ESA Hubble image.

## volk

Copyright (c) 2018-2026 Arseny Kapoulkine (https://github.com/zeux/volk). MIT License; the
licence text is `third_party/volk/LICENSE.md`. volk is vendored unmodified and compiled into the
`.scr`. It loads `vulkan-1.dll` at run time.

## NASA/ESA Hubble imagery

The background sky embeds one Hubble image. STScI treats Hubble imagery as public domain unless
noted, and asks for credit (https://hubblesite.org/copyright).

- `assets/sky/deep-field.jpg`: the Hubble eXtreme Deep Field (STScI 2012-37), unmodified.
  Credit: NASA, ESA, G. Illingworth, D. Magee, and P. Oesch (University of California, Santa
  Cruz), R. Bouwens (Leiden University), and the HUDF09 Team.
