from pathlib import Path
import struct,zlib,re,hashlib,sys
if not __debug__: raise RuntimeError('assertions required')
def parse(b):
 u=lambda i:struct.unpack_from('>I',b,i)[0]
 assert u(0)==0xd00dfeed
 p=u(8); s=u(12); path=[]; d={}
 while p<u(4):
  t=u(p);p+=4
  if t==1:
   end=b.index(b'\0',p);path.append(b[p:end].decode());p=(end+4)&~3;d['/'.join(path)]={}
  elif t==2: path.pop()
  elif t==3:
   size=u(p);name=s+u(p+4);p+=8
   d['/'.join(path)][b[name:b.index(b'\0',name)].decode()]=b[p:p+size];p=(p+size+3)&~3
  elif t==9: break
  elif t!=4: raise ValueError(t)
 return d
def extract(b):
 assert len(b)==655360 and b[:6]==b'\x7fELF\x01\x01'
 assert struct.unpack_from('<HHIII',b,16)==(3,40,1,0x4a400000,52)
 assert struct.unpack_from('<HH',b,42)==(32,4)
 ph=[struct.unpack_from('<8I',b,52+i*32) for i in range(4)]
 assert [p[0] for p in ph]==[0,0,1,0x6474e551]
 assert ph[0][4]==180 and ph[1][1]==4096 and ph[1][4]==240
 _,ofs,va,pa,n,m,flags,_=ph[2]
 assert ofs==0x2080 and va==pa==0x4a400000 and n==m and flags==7 and ofs+n<=len(b)
 assert ph[1][2]>=va+n and ph[1][2]%4096==0
 assert not any(b[ofs+n:])
 assert struct.unpack_from('<II',b,4096)==(21,6)
 digest=lambda d:hashlib.sha384(d).digest()
 assert b[4144:4336]==digest(b[:180])+bytes(48)+digest(b[ofs:ofs+n])+bytes(48)
 print('PASS ARM ELF entry 0x4a400000, MBN v6 header/load SHA384, zero padding. Payload end',ofs+n)
 blobs=[]
 for x in re.finditer(b'\x1f\x8b\x08',b):
  try:buf=zlib.decompress(b[x.start():],31)
  except zlib.error:continue
  blobs.append(buf)
 trees=[parse(buf[y.start():]) for buf in blobs for y in re.finditer(bytes.fromhex('d00dfeed'),buf)]
 assert len(trees)==3
 assert any(b'board_info' in blob and b'main.js' in blob for blob in blobs)
 assert any(b'/sysinfo' in blob and b'uBootKit' in blob for blob in blobs)
 print('PASS compressed device trees, index and main.js',len(blobs),'gzip members')
 return trees,blobs
def main():
 b=Path(sys.argv[1]).read_bytes()
 print('SHA256',hashlib.sha256(b).hexdigest())
 t,blobs=extract(b)
 assert b'U-Boot 2016.01-3011049-er1lan1 (' in b and b'ER1 LAN%d (MDIO %d)' in b
 k='/ess-switch'
 assert t[0]['']['host_name']==b'JDCloud ER1\0' and t[0]['']['machid'].hex()=='08030203'
 assert t[0][k]['ubootkit,er1-lan-only']==b''
 assert all('ubootkit,er1-lan-only' not in tree.get(k,{}) for tree in t[1:])
 for p in range(5):
  row=t[0][k+'/port_phyinfo/port@'+str(p)]
  assert row['phy_address']==struct.pack('>I',24+p)
  assert row['phy_type']==struct.pack('>I',1 if p<4 else 255)
 print('PASS ER1 only, MDIO 24..27, unused slot 4, custom version')
 if len(sys.argv)>2:
  o=Path(sys.argv[2]).read_bytes()
  assert hashlib.sha256(o).hexdigest()=='5f734a6ac0dbdbb6c6d6d90954a920704f74f37504c5417ff42eaa8027e923ac'
  ref,other=extract(o)
  del t[0][k]['ubootkit,er1-lan-only']
  del t[0][k+'/port_phyinfo/port@4']
  assert t==ref
  print('PASS parsed DTs equal original except ER1 flag and fifth slot.')
  print('Identical compressed payloads after decompression:',len(set(blobs)&set(other)))
if __name__=='__main__':main()

