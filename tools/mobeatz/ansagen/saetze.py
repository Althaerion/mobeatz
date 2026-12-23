import csv
Z='null eins zwei drei vier fünf sechs sieben acht neun zehn elf zwölf'.split()+['dreizehn','vierzehn','fünfzehn','sechzehn','siebzehn','achtzehn','neunzehn']
T={2:'zwanzig',3:'dreißig',4:'vierzig',5:'fünfzig',6:'sechzig',7:'siebzig',8:'achtzig',9:'neunzig'}
def zahl(n):
    if n<20: return Z[n]
    if n<100: e,t=n%10,n//10; return ('' if not e else ('ein' if e==1 else Z[e])+'und')+T[t]
    h,r=divmod(n,100); return ('ein' if h==1 else Z[h])+'hundert'+(zahl(r) if r else '')
R=[]
def a(k,t,p='[encouraging]'): R.append((k,t,p))
a('vorwarnung-1','Noch zehn Sekunden, mach dich bereit!','[excited]')
a('vorwarnung-2','Gleich geht es weiter, noch zehn Sekunden!','[excited]')
a('vorwarnung-3','Zehn Sekunden noch, dann kommt der Wechsel!','[excited]')
a('letzter-1','Letzter Abschnitt, gleich hast du es geschafft!','[encouraging]')
a('letzter-2','Das ist schon der letzte Abschnitt!','[encouraging]')
a('haelfte-1','Die Hälfte ist geschafft, du bist richtig gut drauf!','[excited]')
a('haelfte-2','Halbzeit! Weiter so!','[excited]')
a('haelfte-3','Schon die Hälfte! Genau so weiter!')
a('fuenf-minuten-1','Noch fünf Minuten, das schaffst du!')
a('fuenf-minuten-2','Nur noch fünf Minuten, gleich hast du es!')
a('geschafft-1','Geschafft! Das war stark!','[proud]')
a('geschafft-2','Geschafft! Richtig gut gemacht!','[proud]')
a('geschafft-3','Das war es! Du kannst stolz auf dich sein!','[proud]')
for n in range(1,6): a(f'zone-{n}',f'Jetzt Zone {zahl(n)}!')
for n in range(1,31): a(f'stufe-{n}',f'Jetzt Stufe {zahl(n)}!')
for n in range(50,401,10): a(f'watt-{n}',f'Jetzt {zahl(n)} Watt!')
for n in range(40,101,5): a(f'tritte-{n}',f'Jetzt {zahl(n)} Umdrehungen pro Minute!')
for s in (10,15,20,30,40,45,90): a(f'dauer-{s}s',f'{zahl(s).capitalize()} Sekunden lang.','[confident]')
a('dauer-60s','Eine Minute lang.','[confident]')
for m in list(range(2,31))+[35,40,45,50,55,60]: a(f'dauer-{m*60}s',f'{zahl(m).capitalize()} Minuten lang.','[confident]')
for m in range(1,10):
    for x in (15,30,45):
        if m*60+x!=90: a(f'dauer-{m*60+x}s',f"{'Eine Minute' if m==1 else zahl(m).capitalize()+' Minuten'} und {zahl(x)} Sekunden lang.",'[confident]')
with open('saetze.csv','w',encoding='utf-8',newline='') as f: csv.writer(f,delimiter=';',lineterminator='\n').writerows([('datei','satz','betonung')]+R)
print(len(R),sum(len(t)+len(p)+1 for _,t,p in R)); assert len({r[0] for r in R})==len(R)
