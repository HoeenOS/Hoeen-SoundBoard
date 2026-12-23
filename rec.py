# hears one microphone, writes how loud it is (100: as loud as the file) again and again
import sys, time, numpy as np, sounddevice as sd
name = sys.argv[1]
i = next((i for i, d in enumerate(sd.query_devices()) if name in d['name'] and d['max_input_channels'] and sd.query_hostapis(d['hostapi'])['name'] == 'Windows WASAPI'), None)
if i is None: open('level.txt', 'w').write(f'-1 {[d["name"] for d in sd.query_devices()]}'); sys.exit()
def got(data, *_): open('level.txt', 'w').write(str(round(float(np.abs(data).max()) * 1000)))
with sd.InputStream(device=i, samplerate=int(sd.query_devices(i)['default_samplerate']), channels=1, blocksize=9600, callback=got): time.sleep(60)
