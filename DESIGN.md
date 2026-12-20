# A verified QOI decoder and encoder in Rattle

Status: **approved 2026-12-19**, milestone order A, B (encoder), C, D.

## Goal

A QOI ("Quite OK Image") codec in Rattle whose correctness is proved down to the x86-64 executable:

- the decoder returns exactly what a short, readable spec says, for every input, and rejects every malformed file;
- the encoder's output always decodes back to the image it was given, and is never larger than a fixed bound.

It follows upstream's zlib example (`rattle/examples/zlib`): a slow reference that is obviously right, an AnTT twin of it in `specs/`, then faster code proved equal to it.

Format source: the spec in the header comment of `qoi.h` from https://github.com/phoboslab/qoi (commit `ffb2d2cb7`, copied to `~/qoi-ref/src`), which matches https://qoiformat.org/qoi-specification.pdf.

## Setup limits that shape the design

- `rattle-run` proves **one crate** with `src/main.rt` as its root and only the standard library. So everything is one binary crate, named `qoi`, with modules under `src/`.
- Every build rechecks the whole crate. Keep it small, and keep each function short so that it stays within AnTT's step limit.
- `#![targets("x86_64-linux")]`, so `usize` is 64 bits.
- The crate is `#![total]`: no panics, termination proved. Only `main` is `#[unconfined]`, for file IO.

## What the spec says

`specs/Qoi.antt` defines the twin. A file is accepted exactly when all of the following hold. Anything else decodes to `None`.

1. **Header**: 14 bytes: `"qoif"`, a big-endian `u32` width and height, `channels` ∈ {3, 4}, `colorspace` ∈ {0, 1}.
2. **Size**: width ≥ 1, height ≥ 1, and height < 400,000,000 / width, exactly as `qoi.h` checks it, so under 400,000,000 pixels. That is `qoi.h`'s own limit, and it caps the output at 1.6 GB.
3. **Chunks**: the chunks that follow produce exactly width × height pixels. A run that would go past the last pixel is malformed.
4. **End**: then exactly the 8-byte end marker `00 00 00 00 00 00 00 01`, and **nothing after it**.

The image model is:

```
record Image = { width : ℕ, height : ℕ, channels : ℕ, colorspace : ℕ, pixels : List Pixel }
Pixel = (r, g, b, a), each a byte
```

Pixels are always RGBA. `channels` and `colorspace` are only labels, as the format says, and they don't change decoding.

The decoding rules come directly from the spec: the previous pixel starts as (0, 0, 0, 255), the 64-entry index starts as all zeros, the 8-bit tags `RGB` and `RGBA` are checked before the 2-bit ones, `DIFF` and `LUMA` wrap mod 256, and the hash is `(3r + 5g + 7b + 11a) % 64`.

**Stricter than `qoi.h`, on purpose.** `qoi.h`'s decoder quietly cuts off a run that overshoots, and ignores what follows the pixels. This spec rejects both. Every file that a correct encoder writes, including `qoi.h`'s own, is still accepted. I'll note this in the README.

## The theorems

```rattle
// Decoder: exactly the spec, on every input.
pub fn decode(file: &[u8]) -> Option<Image>
    ensures { result ≡ twin.decode file.now }

// Encoder: None exactly when the image can't be a QOI file;
// otherwise its output decodes back to the same image and fits the bound.
pub fn encode(image: &Image) -> Option<Vec<u8>>
    ensures valid   { result ≡ None ↔ plan.valid image.now ≡ false }
    ensures decodes { (bytes : List ℕ) → result ≡ Some bytes → twin.decode bytes ≡ Some image.now }
    ensures bound   { (bytes : List ℕ) → result ≡ Some bytes → length bytes ≤ 22 + 5 * (image.now.width * image.now.height) }
```

`plan.valid` (in `specs/Encode.antt`) says that the dimensions are in range, the pixel list has exactly width × height entries, and the labels are in range.

The encoder theorem doesn't depend on how the encoder chooses its chunks. Any chunks that decode correctly satisfy it, so it can use the usual `qoi.h` strategy (run, then index, then diff, then luma, then RGB or RGBA) freely.

## Milestones

Each milestone ends with a passing `--proved` build and a local git commit.

- **A. Spec and reference decoder.** `specs/Qoi.antt`, plus `src/reference.rt`, which reads one chunk at a time with no tricks and is proved equal to the twin. It also includes test files made by hand, such as a 1×1 image, a run that ends exactly at the last pixel, an overshooting run, a missing end marker and bytes after it, and a bad header. These cover every chunk type.
- **B. Encoder with the round-trip proof.** `src/encode.rt`, using `qoi.h`'s chunk strategy, proved to satisfy the three clauses above. This is the hardest proof. Its key loop invariant is: "decoding the bytes written so far gives the pixels consumed so far, minus the pending run, and ends with the same previous pixel and index as the encoder's state."
- **C. Fast decoder.** Writes into a buffer allocated once, packs pixels into `u32`, fills runs in bulk, and is proved to return exactly what the reference returns. Measure the speed difference.
- **D. CLI and comparison (optional).** `qoi decode in.qoi out.pam` and `qoi encode in.pam out.qoi`, using PAM because unlike PPM it carries alpha, plus a check against `qoi.h` on its test images. **I'll ask before this step**, because it needs network access for the test images and a C compiler to build `qoi.h`.

The order is your choice: B and C are independent, because both are proved against the same spec.

## Layout

```
~/rattle-projects/qoi/
  DESIGN.md  README.md
  HOW-IT-WORKS.md     plain-language explainer, updated at every milestone
  src/main.rt         crate root: #![total], #![targets], mod lines, and later the CLI
  src/image.rt        Image struct and its model
  src/reference.rt    milestone A
  src/encode.rt       milestone B
  src/decode.rt       milestone C
  specs/Qoi.antt      the twin, plus Valid and the size bound
  proofs/Lib.antt     default tactic, lemmas
  proofs/Invariants.antt
```

## How we'll work

- `HOW-IT-WORKS.md` explains the project for a somewhat technical reader: what QOI and Rattle are, what is proved and what isn't, and step by step how decoding, encoding and the proofs work. Each milestone's commit includes its update.

- I write the code; you run each build:
  `podman exec rattle rattle-run --proved --build-only /work/qoi 2>&1 | tee ~/rattle-out/qoi.log`
  Then I read the log and close goals one at a time, batching edits so that each build counts.
- Invariants go in first. I won't weaken a contract, strengthen a `requires`, or add axioms or unproved modules to make a build pass. If a goal can't be closed, I'll say which one and why.
- Contracts can be too weak and still prove. After each milestone, I'll break the body on purpose once to make sure the build refuses it.

## Risks

- **AnTT step limit** on long functions: split them into small helpers with their own contracts.
- **Wrapping byte arithmetic** in `DIFF` and `LUMA`: the spec uses `% 256` throughout, and we'll need a few small modular-arithmetic lemmas.
- **Encoder invariant:** the round trip depends on the encoder's and decoder's index tables staying identical, including through runs. If that becomes too heavy, a fallback is an encoder that never emits `INDEX`. That's still correct, just a bit larger, and I'd tell you before making that change.
- **Memory:** a large proof could need more than 16 GB. If a build dies with exit 137, I'll tell you.

## As built (milestone B, 2026-12-20)

- The bound was tightened to 22 + 5 bytes per pixel, from the 5 bytes per pixel *byte* first written above.
- The encoder files each run's pixel into its index table, as the decoder does. `qoi.h`'s encoder doesn't, so our files can be a byte or two smaller and aren't always byte-identical to `qoi.h`'s. They are still valid QOI.
- The encoder's plan and loop invariant (`Progress`) are in `specs/Encode.antt`. The lemmas are in `proofs/Encoding.antt`, and the two hand-answered goals are in `proofs/Encoder.antt`.
- `reference::fits` gained a second promise, that width × height < 400,000,000, which the encoder needs to compute the pixel count without overflow.

## As built (milestone C, 2026-12-20)

- The fast decoder appends to a `Vec` whose room is reserved once, reads the file by position, and fills runs in one inner loop. A zero-filled buffer written by index was measured first and was no faster, or slower, so it was dropped. Packing pixels into `u32` was not tried.
- It has the same contract as the reference decoder (`result ≡ twin.decode file.now`). The lemmas are in `proofs/FastSpec.antt`, and the 14 hand-answered goals are in `proofs/Fast.antt`.
- On 2048 × 2048 test images it is about 1.15 times as fast as the reference on a photo-like image, and about 3.4 times on flat blocks.

## As built (milestone D, 2026-12-20)

- `qoi decode IN.qoi OUT.pam`, `qoi encode IN.pam OUT.qoi` and `qoi time IN.qoi` are in `src/main.rt`, and PAM is in `src/pam.rt`. This glue is `#[partial]` and has no contract.
- `tools/compare.c` runs `qoi.h`, downloaded to `../qoi-upstream`, on the official test images in `../qoi-images`. Neither folder is in the repository.
- On all 8 official images, decoding matches `qoi.h` and encoding reproduces the official file byte for byte, `edgecase.qoi` included. `qoi.h`'s own encoder doesn't reproduce `edgecase.qoi`.
- On real RGB photos the fast decoder is up to 15% slower than the reference one. Its advantage is on runs.
