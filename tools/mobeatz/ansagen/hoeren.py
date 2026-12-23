import csv,re,sys,subprocess
import numpy as np
from faster_whisper import WhisperModel
m=WhisperModel('small',device='cpu',compute_type='int8',cpu_threads=4,download_root=sys.argv[1])
n=lambda t:re.sub(r'[^a-zäöüß0-9]','',t.lower())
from saetze import zahl
def w(t): return n(re.sub(r'\d+',lambda x:zahl(int(x[0])) if int(x[0])<1000 else x[0],t))
def ton(f): return np.frombuffer(subprocess.run(['ffmpeg','-v','error','-i',f,'-ac','1','-ar','16000','-f','s16le','-'],capture_output=True).stdout,np.int16).astype(np.float32)/32768
bad=0
for r in csv.DictReader(open('saetze.csv',encoding='utf-8'),delimiter=';'):
    s,_=m.transcribe(ton(f"fertig/{r['datei']}.mp3"),language='de',beam_size=3); t=' '.join(x.text.strip() for x in s)
    if w(t)!=n(r['satz']): bad+=1; print(r['datei'],'| soll:',r['satz'],'| gehört:',t,flush=True)
print('abweichend',bad)
