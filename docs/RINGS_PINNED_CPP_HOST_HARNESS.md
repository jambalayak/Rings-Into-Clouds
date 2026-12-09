# Pinned Rings C++ host harness

This harness is deliberately separate from the Marbles C adapter tests. It
compiles and links the real Rings C++ implementation from the exact gitlinks
recorded inside the repository-pinned upstream checkout:

- `third_party/eurorack`: `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- `third_party/eurorack/stmlib`: `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`

The independent `third_party/stmlib` gitlink is not used by this upstream
Rings revision. The host build defines `TEST`, selecting stmlib's portable
C/C++ math and saturation helpers instead of its ARM-only inline assembly.
This changes only the host test build; it does not modify upstream sources or
the firmware build configuration.

## Current fixture

`tests/rings_part_host_test.cc` creates real `rings::Part` instances and
exercises the five approved models at 1, 2, and 4 voice polyphony across
repeated blocks, including note movement and strum edges, and checks that
all output samples remain finite. It also verifies the existing bypass path
is an exact input copy. It intentionally does not compare two live Part
instances: upstream excitation uses shared/global random state, so two
instances processed alternately are not independent deterministic references.

This is a baseline/buildability smoke fixture, not proof of offset-aware behaviour.
The test currently calls only the unchanged legacy `Part::Process()` API.
When `ProcessWithStrumEvents()` is implemented, extend this fixture with
paired legacy/new-API instances for no-event and offset-zero equivalence,
then add an excitation-observer seam for exact event placement and source
mask assertions. Do not fake the Rings DSP with a mock.

## Deliberate limits

- No changes to upstream Rings DSP source.
- No new DSP API or event dispatch implementation.
- No link to `seq.c`, `mix_block`, Marbles, or the live audio path.
- No target firmware build, Harbor package, merge, or release.
- Host output equality is a deterministic regression fixture, not a
  target CPU/RAM or real-time-safety measurement.

Run locally from the repository root after initialising submodules:

```sh
git submodule update --init --recursive
mapfile -t sources < <(
  find third_party/eurorack/rings/dsp \
       third_party/eurorack/stmlib/dsp \
       third_party/eurorack/stmlib/utils \
       third_party/eurorack/stmlib/system \
       -type f -name '*.cc' | sort
)
c++ -std=c++11 -O2 -DTEST -Wall -Wextra \
  -Ithird_party/eurorack \
  tests/rings_part_host_test.cc "${sources[@]}" \
  third_party/eurorack/rings/resources.cc \
  -o /tmp/rings_part_host_test
/tmp/rings_part_host_test
```
