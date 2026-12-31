# nano7-airpods-fix

makes AirPods 4 play sound on an iPod nano 7th gen.

on the stock firmware they pair, they connect, play/pause works, and you hear nothing. this fixes that. no apps, no extra icons, just one tiny file on the ipod.

## will it work on mine?

| ipod | headphones | status |
|---|---|---|
| nano 7th gen, 2015 model, 1.1.2 | AirPods 4 | works |
| nano 7th gen, 2012 model | any | not tested |
| anything else | any | no |

check yours in settings > general > about. if you try other AirPods, open an issue and say how it went.

## before you start

- **turn the ipod's volume way down before you connect.** this sets your headphones' volume for you, and with the curved and loud versions the ipod's volume is the only thing between you and full blast. it does this to any headphones that let the ipod control their volume, not only AirPods
- this puts modded firmware on your ipod. it worked on mine, but flashing can always go wrong and thats on you
- back up your music first
- dont unplug it while its updating

## install

1. download [NanoApps-2015-Model.ipsw](https://github.com/nfzerox/NanoApps/releases/download/build-31946cd88c9f54d0fd9f0f5517c1e78a2f99138e/NanoApps-2015-Model.ipsw). thats the modded firmware from [NanoApps](https://github.com/nfzerox/NanoApps), and its what loads the fix. you dont need their apps
2. plug in the ipod and open it in Finder (mac), or iTunes / Apple Devices (windows)
3. hold **option** (mac) or **shift** (windows), click **Check for Update**, and pick the file. dont click Restore, that erases it
4. let it finish and reboot
5. download **[curved](https://github.com/josiahwelch/nano7-airpods-fix/raw/main/curved/resident.hbapp)**. thats the one i recommend. your headphones follow the ipod's volume, from 20% at the bottom to 100% at the top, with small steps when its quiet and bigger ones when its loud. if you spam the volume buttons it can take about half a second to catch up

   dont want the curve? these are the linear ones. they set your headphones to one level when you connect and leave them there:

   | version | headphones get set to |
   |---|---|
   | [quiet](https://github.com/josiahwelch/nano7-airpods-fix/raw/main/quiet/resident.hbapp) | 50% |
   | [normal](https://github.com/josiahwelch/nano7-airpods-fix/raw/main/normal/resident.hbapp) | 75% |
   | [loud](https://github.com/josiahwelch/nano7-airpods-fix/raw/main/loud/resident.hbapp) | 100% |

   theyre all named `resident.hbapp`, and it has to stay that way or the ipod wont load it. the ipod's own volume still works on top of whichever one you pick
6. open the ipod's disk, make a folder called `Library` at the top level if there isnt one, and put `resident.hbapp` in it. you should end up with `Library/resident.hbapp`. if the disk doesnt show up, turn on disk use for the ipod in Finder or iTunes
7. eject it, unplug it, then hold **sleep + home** till the apple logo

want to check the firmware download? the sha256 is

```
fd1e491ce0c1c38141dde5d9c072c6a59211996e16b3f98bbaabb0e5327b899c
```

already use NanoApps? this replaces its `resident.hbapp`, so their apps stop working. keep a copy of yours if you want to go back.

## connect your airpods

1. when the ipod boots, tap settings, then go back home. that makes sure the fix loads
2. forget the AirPods in settings > bluetooth if theyre already there. they can remember the old id
3. turn bluetooth off on your phone and computer so they dont grab the AirPods
4. AirPods in the case, lid open, double tap the front till it flashes white
5. turn the ipod's volume way down, then pair them and play something. turn it up slow

## still no sound?

- restart the ipod, then do the connect steps again
- turn bluetooth off and back on, on the ipod
- check the file is at `Library/resident.hbapp` and not `resident.hbapp.txt` or something

## too loud or too quiet?

download a different version, replace `Library/resident.hbapp` on the ipod with it, and restart.

## undo it

- **just the fix:** delete `Library/resident.hbapp` and restart
- **everything:** flash apple's 1.1.2 firmware the same way you flashed this one

if the ipod wont start right, hold sleep + home to restart it, plug it in, and delete the file.

## what was wrong

1. **timestamps.** every bluetooth audio packet says when it should play, counted in samples. the nano counts in milliseconds, so it goes up 14 per packet when it should go up 640. AirPods stop the stream after about 3 seconds
2. **the id.** the nano says its an apple usb device (`05AC:1266`). with that id the AirPods cut out after about a second, even with good timestamps. with a normal linux id (`1D6B:0246`) they play fine. my guess is they expect something from apple devices that the nano doesnt do
3. **volume.** with 1 and 2 fixed it was still silent. setting the AirPods' volume when they connect is what got sound out. i think they were sitting at 0%, but i havent proven that part

the first two were measured by recording bluetooth traffic and playing test tones from a linux laptop.

want a different level than the ones up top? change the numbers in the `Makefile` and build it. 0 is silent, 127 is 100%. for a different curve, change the `curve` table in `src/airpods_fix.c`. `make test` checks for the stock curve, so change it in `tools/test.py` too.

nothing gets written to the firmware by this file. it patches memory at boot, and only if the original bytes are what it expects.

## build it yourself

needs clang and `ld.lld` from llvm, plus python 3.

```bash
pip install -r requirements.txt
make test
```

that builds all four versions and runs them on an emulated cpu with the stock code bytes in place. on a mac you probably need `make test CLANG=$(brew --prefix llvm)/bin/clang` and `brew install llvm lld`, since apple's clang isnt the one i tested with.

## credits

- [NanoApps](https://github.com/nfzerox/NanoApps) for the firmware and the loader
- [NanoBtFix](https://github.com/Merquice/NanoBtFix) for finding and fixing the timestamp bug
- [n7airpods](https://github.com/danfragoso/n7airpods) for the bluetooth id and volume hook points

MIT license. not made or approved by apple.
