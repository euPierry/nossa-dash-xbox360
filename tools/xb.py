# Acesso à FTP da Nossa Dash (porta 2121)
import ftplib, io, time, sys, os
IP = os.environ["XBOX_IP"]  # export XBOX_IP=... XBOX_FTP_USER=... XBOX_FTP_PASS=... (os mesmos de game:\ftp.cfg)
def conn():
    for i in range(20):
        try:
            f = ftplib.FTP(); f.connect(IP, 2121, 60); f.login(os.environ["XBOX_FTP_USER"], os.environ["XBOX_FTP_PASS"]); f.voidcmd("TYPE I"); return f
        except Exception: time.sleep(2)
    raise SystemExit("sem conexao")
def get(f, name):
    o = io.BytesIO(); f.retrbinary('RETR ' + name, o.write); return o.getvalue()
def site_copy(f, path):
    f.sendcmd('SITE COPY ' + path); return get(f, 'copia.bin')
