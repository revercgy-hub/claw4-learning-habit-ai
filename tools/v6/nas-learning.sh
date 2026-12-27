#!/usr/bin/env bash
# Run on the NAS, next to the existing LA-10 start.sh / stop.sh.
set -euo pipefail
cd "$(dirname "$0")"
umask 077
test -x ./start.sh && test -x ./stop.sh || { echo "Missing validation stack"; exit 1; }
exec 8>run/family-control.lock
flock -n 8 || { echo "Busy"; exit 1; }
ports=(3104 3105 3106 8743 8744)
services=(learning seven eight local device)
count=0
for i in "${!ports[@]}"; do
  port=${ports[i]}
  pidfile=run/${services[i]}.pid
  listener=$(ss -lntpH "sport = :$port")
  if [[ -n $listener ]]; then
    pid=$(cat "$pidfile")
    [[ "$pid" =~ ^[1-9][0-9]+$ && "$listener" == *"pid=$pid,"* ]] || { echo "Unexpected listener $port"; exit 1; }
    ((count+=1))
  fi
done
check(){
  for port in 3104 3105 3106; do
    code=$(curl --noproxy '*' --max-time 6 -sS -o /dev/null -w '%{http_code}' "http://127.0.0.1:$port/api/device/today")
    [[ $code == 401 ]] || { echo "Unexpected device status $code"; return 1; }
  done
  curl --noproxy '*' --max-time 6 --cacert tls/local.crt -fsS -o /dev/null https://127.0.0.1:8743/health
  curl --noproxy '*' --max-time 6 --cacert ../lan-tls/ca.crt -fsS -o /dev/null https://192.168.3.100:8744/health
  echo 'Validation ready. TLS verified. Anonymous study denied.'
}
case ${1:-status} in
  status)
    docker ps --format '{{.Names}} {{.Status}}' | grep -E '^(learning-accelerator-app-1|claw4-xiaozhi-v6) '
    echo "Validation listeners $count/5"
    openssl x509 -in tls/test.crt -noout -enddate
    if [[ $count == 5 ]]; then check; fi ;;
  start)
    openssl verify -verify_ip 192.168.3.100 -CAfile ../lan-tls/ca.crt tls/test.crt
    openssl verify -verify_ip 127.0.0.1 -CAfile tls/local.crt tls/local.crt
    bash ./start.sh 8>&-
    check ;;
  stop)
    if ss -ntH state established | grep -E ':(874[34]|310[456])[[:space:]]' >/dev/null; then
      echo "Active validation connection. Retry when idle."; exit 1
    fi
    if [[ $count != 0 ]]; then bash ./stop.sh 8>&-; fi
    for port in "${ports[@]}"; do
      [[ -z $(ss -lntH "sport = :$port") ]] || exit 1
    done
    echo 'Validation stopped. Paired device data retained.' ;;
  *) echo 'Use status, start or stop';exit 2 ;;
esac
