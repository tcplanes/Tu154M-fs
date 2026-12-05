# SND: decode extract/ogg/*.ogg -> extract/wav/*.wav (PCM 16-bit, original rate/channels) with a locally installed ffmpeg.
# Usage: ogg2wav.py <ogg_dir> <wav_dir> [ffmpeg.exe]
# Prints one line per file + a summary; exits 1 if any file failed or decoded to silence.
import os, subprocess, sys, wave, struct

src, dst = sys.argv[1], sys.argv[2]
ff = sys.argv[3] if len(sys.argv) > 3 else r'C:\Program Files\Kdenlive\bin\ffmpeg.exe'
os.makedirs(dst, exist_ok=True)
bad = 0
for f in sorted(os.listdir(src)):
    if not f.endswith('.ogg'):
        continue
    out = os.path.join(dst, f[:-4] + '.wav')
    r = subprocess.run([ff, '-v', 'error', '-y', '-i', os.path.join(src, f), '-c:a', 'pcm_s16le', out],
                       capture_output=True, text=True)
    if r.returncode or not os.path.exists(out):
        print('ERR', f, r.stderr.strip()[:200]); bad += 1; continue
    with wave.open(out) as w:
        n, ch, rate = w.getnframes(), w.getnchannels(), w.getframerate()
        raw = w.readframes(n)
    pk = max((abs(v) for v in struct.unpack('<%dh' % (len(raw) // 2), raw)), default=0)
    flag = '' if pk > 30 else '  SILENT'
    bad += bool(flag)
    warn = ('  (ffmpeg: ' + r.stderr.strip().splitlines()[0][:80] + ')') if r.stderr.strip() else ''
    print(f'{f[:-4]:28s} {rate} Hz ch{ch} {n / rate:7.2f} s peak {pk:5d}{flag}{warn}')
print('decoded', len([x for x in os.listdir(dst) if x.endswith('.wav')]), 'bad', bad)
sys.exit(1 if bad else 0)
