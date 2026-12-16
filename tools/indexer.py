"""Build local search tables from Music Assistant metadata in memory."""
from collections import defaultdict
import unicodedata as ud

def normal(s):
    return ''.join(c for c in ud.normalize('NFKD', s.casefold()) if not ud.combining(c))

def emit(out,pool,songs,artists,albums,lists,ids,extra=()):
    out.mkdir(exist_ok=True,parents=True)
    with (out/'catalog.cpp').open('w',encoding='ascii') as f:
        f.write('#include "catalog.h"\nconst char pool[] =\n')
        for j in range(0,len(pool),128):
            f.write('"'+''.join(chr(c) if 32<=c<127 and c not in (92,34,63) else '\\%03o'%c for c in pool[j:j+128])+'"\n')
        f.write(';\n')
        for name,data,typ in [('songs',songs,'Song'),('artists',artists,'Group'),('albums',albums,'Group'),('lists',lists,'Group'),*extra]:
            f.write('const %s %s[]={\n'%(typ,name))
            for row in data: f.write('{'+','.join(map(str,row))+'},\n')
            if not data: f.write('{},\n')
            f.write('};\nconst int n%s=%d;\n'%(name,len(data)))
        f.write('const uint16_t members[]={\n')
        for j in range(0,len(ids),32): f.write(','.join(map(str,ids[j:j+32]))+',\n')
        f.write('};\n')

def generate(data,out):
    tracks=sorted(data['tracks'],key=lambda t:normal(t['name']))
    albums=sorted(data['albums'],key=lambda a:normal(a['name']+' '+a['by']))
    artists=sorted(data['artists'],key=lambda a:normal(a['name']))
    if not 0<len(tracks)<65535 or len(albums)>=65535 or len(artists)>=16384:
        raise ValueError('El índice rebasa los límites de la Tab5')
    playlists=list(data.get('samples', []))
    playlists.extend((p['name'],[],int(p['id'])) for p in data['playlists'])
    pool=bytearray()
    offsets={}
    def off(text):
        text=text or ''
        if text not in offsets:
            offsets[text]=len(pool)
            pool.extend(text.encode('utf8')+b'\0')
        return offsets[text]
    off('')
    album_index={a['id']:i for i,a in enumerate(albums)}
    by_album=defaultdict(list)
    by_artist=defaultdict(list)
    credits=defaultdict(set)
    songs=[]
    for i,t in enumerate(tracks):
        if not t['paths']:raise ValueError('Falta la ruta física de una pista')
        path=t['paths'][0]
        folder,fn=path.rsplit('/',1) if '/' in path else ('',path)
        aid=t['album']
        album=albums[album_index[aid]]['name'] if aid in album_index else ''
        songs.append((off(t['name']),off(t['by']),off(album),off(folder),off(fn),t['duration']))
        by_album[aid].append(i)
        for artist in set(t['artists']):
            by_artist[artist].append(i)
            if aid in album_index:credits[artist].add(album_index[aid])
    for i,a in enumerate(albums):
        for artist in a['artists']:credits[artist].add(i)
    def order(i):
        t=tracks[i]
        return album_index.get(t['album'],65535),t['disc'],t['number'],i
    members=[]
    def group(name,by,indices,server_id=0):
        start=len(members)
        members.extend(indices)
        return off(name),off(by),start,len(indices),int(server_id)
    album_rows=[group(a['name'],a['by'],sorted(by_album[a['id']],key=order),a['id']) for a in albums]
    artist_rows=[]
    discs=[]
    for artist in artists:
        key=artist['id']
        ids=by_artist[key]
        if not ids:
            ids=[j for i in sorted(credits[key]) for j in by_album[albums[i]['id']]]
        artist_rows.append(group(artist['name'],'',sorted(ids,key=order),key))
        albums_for_artist=sorted(credits[key],key=lambda i:(key not in albums[i]['artists'],i))
        discs.append(group('','',albums_for_artist))
    lists=[group(name,'',ids,sid) for name,ids,sid in sorted(playlists,key=lambda p:normal(p[0]))]
    assert len(songs)==len(data['tracks']) and all(0<=i<65535 for i in members)
    print(len(songs),'pistas',len(artists),'artistas',len(albums),'álbumes',len(lists),'listas')
    emit(out,pool,songs,artist_rows,album_rows,lists,members,[('discography',discs,'Group')])
