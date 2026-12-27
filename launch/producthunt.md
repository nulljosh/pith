Name (<=40 chars):
Pith

Tagline (<=60 chars):
Squeezes files smaller than xz, starting from the middle

Description (<=260 chars):
Pith packs files from the middle outward, guessing each byte from the ones before it. On the Canterbury test files it makes them 7.4 times smaller, where xz manages 5.7. 3D models shrink by 88%. Every byte comes back. Free and open source.

Topics (3):
Open Source, Developer Tools, Command Line Tools

First comment (maker story):
Middle-out compression was a joke on a TV show. I wanted to know what happens if you really do it.

Pith starts at the middle of a file and works outward both ways at once, guessing each byte from the ones it has just written. On the Canterbury test files it comes to 378,855 bytes, against 492,276 for xz and 731,193 for gzip. STL files, the kind you send to a 3D printer, shrink by 88%.

What it is bad at: JPEG, MP3 and MP4 are packed already and barely move, and gzip is still far quicker. Pith does 3 to 4 MB a second on one core.

The script that makes those numbers is in the repo, so you can check them. Try it on your own files and tell me where it loses.

Pricing line:
Free and open source.

Links:
Web: https://pith.jaybulb.com
GitHub: https://github.com/nulljosh/pith
Install: brew install nulljosh/tap/pith
