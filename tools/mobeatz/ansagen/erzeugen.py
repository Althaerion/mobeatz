# Erzeugt die fehlenden Tondateien. Schlüssel nur aus der Umgebung: ELEVENLABS_API_KEY
import csv,json,os,sys,time,urllib.request,urllib.error
from concurrent.futures import ThreadPoolExecutor
K=os.environ['ELEVENLABS_API_KEY']; V='FGY2WhTYpPnrIDTdsKH5'
def f(r):
    p=f"roh/{r['datei']}.mp3"
    if os.path.exists(p): return None
    b=json.dumps({'text':r['betonung']+' '+r['satz'],'model_id':'eleven_v4','language_code':'de','seed':7,'voice_settings':{'stability':.5,'similarity_boost':.75}}).encode()
    for i in range(5):
        q=urllib.request.Request(f'https://api.elevenlabs.io/v1/text-to-speech/{V}?output_format=mp3_44100_128',b,{'xi-api-key':K,'Content-Type':'application/json'})
        try:
            d=urllib.request.urlopen(q,timeout=60).read(); open(p,'wb').write(d); return None
        except urllib.error.HTTPError as e:
            if e.code!=429: return r['datei'],e.code,e.read()[:200]
            time.sleep(3*(i+1))
        except OSError as e: time.sleep(3)
    return r['datei'],'aufgegeben'
print([x for x in ThreadPoolExecutor(3).map(f,csv.DictReader(open('saetze.csv',encoding='utf-8'),delimiter=';')) if x])
