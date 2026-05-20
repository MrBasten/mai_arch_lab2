#!/usr/bin/env bash
set -euo pipefail

host="${HOST:-http://localhost:8080}"
tmp_body="$(mktemp)"

status="$(curl -sS -o "$tmp_body" -w '%{http_code}' "$host/api/v1/hotels")"
body="$(cat "$tmp_body")"
rm -f "$tmp_body"

echo "GET /api/v1/hotels"
echo "status: $status"
echo "body: $body"

if [ "$status" != "200" ]; then
  echo "expected HTTP 200" >&2
  exit 1
fi

echo "check passed"
