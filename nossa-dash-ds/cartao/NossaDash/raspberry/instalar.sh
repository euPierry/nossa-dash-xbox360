#!/bin/sh
# Prepara um Raspberry Pi para dar capas ao DS pelo Wi-Fi: cria a rede aberta "NossaDash", que só serve para isso.
# uso: sudo sh instalar.sh [placa de Wi-Fi, normalmente wlan0]      para desfazer: sudo sh instalar.sh remover
set -eu
cd "$(dirname "$0")"
destino=/opt/nossa-dash
[ "$(id -u)" = 0 ] || { echo "Rode com sudo: sudo sh instalar.sh" >&2; exit 1; }

if [ "${1:-}" = remover ]; then
	systemctl disable --now nossa-dash-rede nossa-dash-enderecos nossa-dash-capas 2>/dev/null || true
	rm -f /etc/systemd/system/nossa-dash-rede.service /etc/systemd/system/nossa-dash-enderecos.service /etc/systemd/system/nossa-dash-capas.service
	rm -f /etc/NetworkManager/conf.d/nossa-dash.conf
	systemctl daemon-reload
	systemctl reload NetworkManager 2>/dev/null || true
	rm -rf /opt/nossa-dash /var/lib/nossa-dash
	echo "Pronto: o Wi-Fi do Raspberry voltou ao normal. A sua pasta de capas continua onde estava."
	exit 0
fi

placa=${1:-wlan0}
[ -d "/sys/class/net/$placa" ] || { echo "Não achei a placa de Wi-Fi $placa. As que existem: $(ls /sys/class/net | tr '\n' ' ')" >&2; exit 1; }
if ip route show default | grep -q "dev $placa"; then
	echo "O Raspberry está usando o Wi-Fi ($placa) para a internet, e a rede do DS precisa dele só para ela." >&2
	echo "Ligue o Raspberry no roteador com um cabo de rede, desligue o Wi-Fi dele e rode de novo." >&2
	echo "Outra saída é um adaptador Wi-Fi USB só para o DS: sudo sh instalar.sh wlan1" >&2
	exit 1
fi

pessoa=${SUDO_USER:-root}
casa=$(getent passwd "$pessoa" | cut -d: -f6)
capas=$casa/capas

echo "Instalando os programas ..."
apt-get update -q
apt-get install -y -q --no-install-recommends hostapd dnsmasq-base nftables python3 python3-pil rfkill iproute2

mkdir -p "$destino" "$capas" /var/lib/nossa-dash /etc/NetworkManager/conf.d
chown "$pessoa": "$capas"
cp servidor.py ../sistema/baixar-capas.py ../sistema/nomes.txt "$destino/"
id nossa-dash >/dev/null 2>&1 || useradd --system --no-create-home --shell /usr/sbin/nologin nossa-dash
chown nossa-dash: /var/lib/nossa-dash

# O DS só fala 802.11b, a 1 e 2 Mbps, sem WPA. Por isso a rede é aberta, e o firewall abaixo só deixa ela chegar nas capas.
cat > "$destino/hostapd.conf" <<FIM
interface=$placa
driver=nl80211
ssid=NossaDash
country_code=BR
hw_mode=g
channel=1
beacon_int=100
preamble=0
auth_algs=1
wpa=0
wmm_enabled=0
ieee80211n=0
supported_rates=10 20 55 110
basic_rates=10 20
ignore_broadcast_ssid=0
max_num_sta=4
FIM

cat > "$destino/firewall.nft" <<FIM
table inet nossa_dash
delete table inet nossa_dash
table inet nossa_dash {
	chain entrada {
		type filter hook input priority -10; policy accept;
		iifname "$placa" udp dport 67 accept
		iifname "$placa" tcp dport 8360 accept
		iifname "$placa" icmp type echo-request accept
		iifname "$placa" drop
	}
	chain passagem {
		type filter hook forward priority -10; policy accept;
		iifname "$placa" drop
		oifname "$placa" drop
	}
}
FIM

cat > /etc/NetworkManager/conf.d/nossa-dash.conf <<FIM
[keyfile]
unmanaged-devices=interface-name:$placa
FIM

cat > /etc/systemd/system/nossa-dash-rede.service <<FIM
[Unit]
Description=Nossa Dash: rede Wi-Fi para o DS
After=NetworkManager.service
Wants=nossa-dash-enderecos.service nossa-dash-capas.service

[Service]
ExecStartPre=-/usr/sbin/rfkill unblock wlan
ExecStartPre=/usr/sbin/nft -f $destino/firewall.nft
ExecStartPre=/usr/sbin/ip address replace 192.168.36.1/24 dev $placa
ExecStart=/usr/sbin/hostapd $destino/hostapd.conf
ExecStopPost=-/usr/sbin/ip address del 192.168.36.1/24 dev $placa
ExecStopPost=-/usr/sbin/nft delete table inet nossa_dash
Restart=on-failure
RestartSec=5

[Install]
WantedBy=multi-user.target
FIM

cat > /etc/systemd/system/nossa-dash-enderecos.service <<FIM
[Unit]
Description=Nossa Dash: endereço de rede para o DS
PartOf=nossa-dash-rede.service
After=nossa-dash-rede.service

[Service]
ExecStart=/usr/sbin/dnsmasq --keep-in-foreground --conf-file=/dev/null --port=0 --interface=$placa --bind-dynamic --dhcp-authoritative --dhcp-range=192.168.36.10,192.168.36.50,255.255.255.0,2h --dhcp-option=option:router,192.168.36.1 --dhcp-leasefile=/run/nossa-dash.leases
Restart=always
RestartSec=5
FIM

cat > /etc/systemd/system/nossa-dash-capas.service <<FIM
[Unit]
Description=Nossa Dash: capas para o DS
PartOf=nossa-dash-rede.service
After=nossa-dash-rede.service

[Service]
User=nossa-dash
ExecStart=/usr/bin/python3 $destino/servidor.py --pasta "$capas"
Restart=always
RestartSec=5
ProtectSystem=strict
ProtectHome=read-only
ReadWritePaths=/var/lib/nossa-dash
NoNewPrivileges=yes
FIM

systemctl daemon-reload
systemctl reload NetworkManager 2>/dev/null || true
systemctl enable nossa-dash-rede
systemctl restart nossa-dash-rede nossa-dash-enderecos nossa-dash-capas
sleep 5
if ! systemctl is-active --quiet nossa-dash-rede || ! systemctl is-active --quiet nossa-dash-enderecos || ! systemctl is-active --quiet nossa-dash-capas; then
	echo "Alguma parte não ligou. O motivo aparece aqui:" >&2
	journalctl -n 20 --no-pager -u nossa-dash-rede -u nossa-dash-enderecos -u nossa-dash-capas >&2
	exit 1
fi
echo
echo "Pronto. A rede NossaDash está no ar, e volta sozinha quando o Raspberry liga."
echo "As suas capas vão na pasta $capas"
# o programa das capas roda sem poder nenhum: a pasta da pessoa pode estar fechada para ele
if ! setpriv --reuid=nossa-dash --regid=nossa-dash --clear-groups test -r "$capas" -a -x "$capas"; then
	echo "Falta deixar o programa ler essa pasta. Rode: chmod o+x $casa"
fi
echo "No DS: Menu da dash, Capas por Wi-Fi."
