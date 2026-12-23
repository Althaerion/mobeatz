#!/bin/bash
# Stille am Rand weg, gleiche Lautstärke, mono
mkdir -p fertig
ls roh/*.mp3 | xargs -P 6 -I{} bash -c 'f=$(basename {}); ffmpeg -v error -y -i {} -af "silenceremove=start_periods=1:start_threshold=-60dB:start_silence=0.12,areverse,silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.12,areverse,loudnorm=I=-16:TP=-1.5:LRA=11" -ac 1 -ar 44100 -b:a 80k fertig/$f </dev/null'
