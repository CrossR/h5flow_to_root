# HDF5 Loader MVP

Converts ND-LAr h5flow (HDF5) files straight to the ROOT format LArRecoND
reads, in C++. This replaces running `h5_to_root_ndlarflow.py` followed by
`rootToRootConversion.C`. It can also be used as a library, and can show events
in the [HepEVD](https://github.com/CrossR/HepEVD) event display.

## Setup Instructions

First, clone this repository and its submodules (HighFive and HepEVD):

```bash
git clone --recurse-submodules https://github.com/CrossR/hdf5_loader_mvp.git
```

Then we need to enter the project, and setup the build directory:

```bash
cd hdf5_loader_mvp
mkdir build
cd build
```

Setup your environment. On a GPVM, you can follow the commands below. On say a Mac, you'd need to install HDF5 via Brew.

```bash
source /cvmfs/larsoft.opensciencegrid.org/spack-fnal-v1.1.1/setup-env.sh
spack load gcc@12.5.0/jwtfpk6
spack load hdf5@1.12.3/yd4x4uo
spack load root@6.28.12/4noehpy
```

Then we can build the project:

```bash
cmake ..
make -j
```

## Usage

Convert a file:

```bash
./test_h5_reader /pnfs/dune/scratch/users/rcross/temp/MiniProdN5p1_NDComplex_FHC.flow.full.sanddrift.0000002.FLOW.hdf5
```

| Option | What it does |
|---|---|
| `--output <path>` | Output ROOT file. Defaults to `event_products.root`. |
| `--hit-type <type>` | Which hits to read: `prompt` (default), `merged` or `final`. |
| `--data` | The input is real data, so has no MC truth. |
| `--display` | Also show each event in the event display. |

### Event display

With `--display`, each event is shown in turn. When it says

```
> Starting HepEVD server on http://localhost:5555...
```

open that address in a browser, and you should see the hits and MC hits from the file.
(You may need to open up a new SSH session and add `-L 5555:localhost:5555` to
whatever SSH command you used to connect to the GPVM, so that you can forward
the port to your local machine, changing the port number used if the command
line above says a different port is being used.)

### As a library

```cpp
#include "ndlar/interface.hpp"

ndlar::hdf5::HDF5EventProvider provider("input.FLOW.hdf5");

for (size_t i = 0; i < provider.get_num_events(); ++i)
{
    const ndlar::hdf5::EventProducts event = provider.get_event(i);
    // event.hits.x, event.particles.pdg, ...
}
```

After `make install`, use `find_package(ndlar_hdf5_reader)` and link against
`ndlar_hdf5_reader::ndlar_hdf5_reader`.

## How the input files are laid out

You don't need to know HDF5 to work on this, just two ideas that h5flow builds
on top of it.

**Tables** are lists of rows with named columns. `charge/calib_prompt_hits/data`
has one row per hit, with columns `x`, `y`, `z`, `E` and so on.

**Links** say which rows of one table go with which rows of another. For
example, `charge/events/ref/charge/calib_prompt_hits/` records which hits are in
each event.

To make an event, we follow these links:

```
event ──> hits ──> backtrack (how much each true segment contributed to a hit)
  │
  ├─────> external triggers
  │
  └─────> prompt hits ──> packets ──> true segments ──> spill ID

spill ID ──> all segments, true particles and neutrino interactions in the spill
```

To look inside a file:

```bash
h5ls -r file.hdf5                                 # every table and link
h5ls -v file.hdf5/charge/calib_prompt_hits/data   # the columns of one table
```

## Where to make changes

| To change... | Edit |
|---|---|
| Where something is found in the input file | [paths.hpp](include/ndlar/hdf5/paths.hpp) |
| Which columns are read from a table | [schema.hpp](src/hdf5/schema.hpp) |
| How an event is put together | [interface.cpp](src/interface.cpp) |
| How MC truth is read and converted | [truth.cpp](src/hdf5/truth.cpp) |
| What ends up in the ROOT file | [to_root.cpp](src/to_root.cpp) |
| Command line options | [ndlar_reader_app.cpp](src/ndlar_reader_app.cpp) |

[readers.hpp](src/hdf5/readers.hpp) holds the code that actually talks to HDF5,
and shouldn't need to change often.

For example, to add a new column from the true particles to the output:

1. Add it to `Trajectory` in `schema.hpp`, and to its `NDLAR_TABLE` list.
2. Add a vector for it to `Particles` in [types.hpp](include/ndlar/hdf5/types.hpp).
3. Fill that vector in `append_trajectories` in `truth.cpp`.
4. Add a `tree_->Branch(...)` line in `to_root.cpp`.

## Checking the output

After a change that shouldn't alter the output, convert a file before and after,
and compare the two:

```bash
python scripts/compare.py before.root after.root
```

The same script compares against the original Python conversion:

```bash
python h5_to_root_ndlarflow.py input.hdf5 0 0 0 uproot.root
root -l -b -q 'rootToRootConversion.C(true, "uproot.root", "original.root")'
./test_h5_reader input.hdf5 --output new.root
python scripts/compare.py original.root new.root
```

For MC, the output should be identical. Where the two are known to differ:

* A hit with no backtrack link gets no truth here. The Python can give it
  values that should have been masked out.
* With `--data`, the Python script drops most of the hits in large events (it
  splits events into chunks using one size, but slices them using another).

## Third-Party Software & Licenses

This project includes source code from the following third-party projects:

* **HDF5 LZF Filter (`src/lzf/`)**: Embedded standalone LZF compression filter derived from [h5py](https://github.com/h5py/h5py) (BSD License) and Marc Alexander Lehmann's [liblzf](http://oldhome.schmorp.de/marc/liblzf.html).
