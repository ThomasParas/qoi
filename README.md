# qoi: a QOI image codec, proved correct

A decoder and encoder for [QOI](https://qoiformat.org), the "Quite OK Image" format, written in
Rattle. Rattle is a Rust-like language whose contracts are
checked by a proof assistant. Every build proves the code against a formal spec of the format.

## What is proved

The spec (`specs/Qoi.antt`) describes what a QOI file decodes to, in about 190 lines of AnTT,
written to be checked by reading. Against it, the build proves:

- **Decoding is exact.** `reference::decode` returns exactly the image the spec gives for any input
  bytes, and "no image" for anything malformed.
- **The fast decoder agrees.** `fast::decode` has the same contract, so for every input it returns
  the same result as the reference decoder.
- **Encoding round-trips.** `encode::encode` refuses an image exactly when no QOI file can hold it.
  Otherwise its output decodes, by the spec, back to exactly the image it was given, in at most
  22 + 5 × width × height bytes.
- **Safety.** All of this code is total: no panic, no out-of-bounds access, no overflow, no infinite loop.

As a check that the proofs bite, copies with a deliberate one-byte mistake in the decoder, the
encoder or the fast decoder were each refused by the build.

## Checked against the reference implementation

On all 8 [official test images](https://qoiformat.org/qoi_test_images.zip), compared with
[`qoi.h`](https://github.com/phoboslab/qoi):

- Both decoders give exactly the pixels that `qoi.h` gives.
- The encoder reproduces every official `.qoi` file **byte for byte**. That includes `edgecase.qoi`,
  which `qoi.h`'s own encoder doesn't reproduce.
- `qoi.h` decodes every file the encoder writes back to the original pixels.

Speed is on a par with `qoi.h` (best of 10, -O3, one machine; ms):

| Image | `qoi.h` decode | fast decode | `qoi.h` encode | encode |
|---|---|---|---|---|
| dice, 800 × 600 RGBA | 0.94 | 0.81 | 1.44 | 1.10 |
| kodim10, 512 × 768 RGB | 2.57 | 2.34 | 2.86 | 3.08 |
| wikipedia_008, 1152 × 858 RGB | 6.50 | 5.86 | 6.93 | 8.38 |
| qoi_logo, 448 × 220 RGBA | 0.17 | 0.04 | 0.23 | 0.14 |

The fast decoder's gain comes from writing runs in bulk. On RGB photos with few runs, the plainer
reference decoder is up to 15% faster than it.

## What is not proved

- **That the spec is the format.** The spec is a translation of the format's description. The
  match with the official files above is strong evidence, but it is a test, not a proof.
- **The command-line glue.** PAM reading and writing (`src/pam.rt`) and argument handling are
  memory-safe but have no contract. Whatever the PAM reader produces still goes through the proved
  encoder.
- **The toolchain.** The proofs are only as trustworthy as the Rattle build that checked them.
- **Memory.** A very large image can still exhaust memory. As in `qoi.h`, images are limited to
  400 million pixels.

## Building and using

```
rattle-run --proved --release -o qoi path/to/qoi        # prove, build, and run the 26 tests
```

The program runs its tests when given no arguments. Otherwise it converts between QOI and
[PAM](https://netpbm.sourceforge.net/doc/pam.html):

```
qoi decode in.qoi out.pam      # QOI to PAM, with the fast decoder
qoi encode in.pam out.qoi      # PAM to QOI; PAM depth 3 or 4, maxval 255
qoi time in.qoi                # times both decoders and the encoder on a file
qoi bench                      # times the decoders on two made-up 2048 × 2048 images
```

`tools/compare.c` runs `qoi.h` on the same jobs, for the comparison above. `qoi.h` is not included
in this repository. Download it and build the program with
`cc -O3 -I DIR_WITH_QOI_H -o compare tools/compare.c`.

## Layout

```
specs/Qoi.antt        the format, as a formal spec (the part to read)
specs/Encode.antt     the encoder's plan: which chunk it writes for each pixel
src/reference.rt      the reference decoder
src/fast.rt           the fast decoder
src/encode.rt         the encoder
src/pam.rt, main.rt   PAM glue, command line and tests
proofs/               the proofs: invariants, lemmas and answers to the goals the build leaves
tools/compare.c       comparison with qoi.h
DESIGN.md             the plan and what was built at each milestone
```

QOI was designed by Dominic Szablewski. This project shares no code with `qoi.h`.
