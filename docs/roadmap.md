# Roadmap

## Compression
| Next | Why | Status |
|---|---|---|
| Faster model (lazy neighbour scan, fewer tables on runs) | 2 MB a second is slow | open |
| Cheaper early passes | middle-out costs about 4 percent against left to right | open |
| Second mixer layer and a final correction stage | usual next step for this model | open |
| Fixed-width record model | xz wins `kennedy.xls`, `ptt5`, `sum` | open |
| Threads, one per block | blocks are independent | open |
| Bigger benchmark set (Silesia, large Canterbury) | 11 files is a small sample | open |

## Apps
| Next | Status |
|---|---|
| Command line | done |
| Terminal UI | open |
| Mac app | open |
| Linux and Joshua Tree apps | open |

## Landing
Compared with plank.jaybulb.com and keyrate, and with the zstd and Ghostty pages.

| Gap | Who has it | Size | Status |
|---|---|---|---|
| A demo of it running, in the hero | plank, Ghostty | M | done: the 63 byte walk |
| Painted hero art | plank, Joshua Tree | M | drawn in SVG, no painting yet |
| Real compression in the browser (drop a file) | none of them | L | open |
| Per-file chart, not only the total | zstd | S | open |
| Share image (og.png) | plank | S | open |
| Version in the footer | plank | S | open, needs a first release |
