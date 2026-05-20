#!/usr/bin/env bash
set -euo pipefail

host="${HOST:-http://localhost:8080}"

curl_json() {
  curl -sS "$@" -H 'Content-Type: application/json'
}

register_response="$(curl_json -X POST "$host/api/v1/auth/register" -d '{
  "login": "ivan",
  "password": "pass",
  "first_name": "Ivan",
  "last_name": "Petrov"
}')"

token="$(curl_json -X POST "$host/api/v1/auth/login" -d '{
  "login": "ivan",
  "password": "pass"
}' | sed -n 's/.*"token":"\([^"]*\)".*/\1/p')"

test -n "$token"

hotel="$(curl_json -X POST "$host/api/v1/hotels" \
  -H "Authorization: Bearer $token" \
  -d '{"title":"Nevsky Hotel","city":"Saint Petersburg","address":"Nevsky 10","rooms":12}')"

hotel_id="$(printf '%s' "$hotel" | sed -n 's/.*"id":\([0-9]*\).*/\1/p')"
test -n "$hotel_id"

curl_json "$host/api/v1/hotels?city=Saint%20Petersburg" | grep -q 'Nevsky Hotel'

booking="$(curl_json -X POST "$host/api/v1/bookings" \
  -H "Authorization: Bearer $token" \
  -d "{\"user_id\":1,\"hotel_id\":$hotel_id,\"date_from\":\"2026-06-01\",\"date_to\":\"2026-06-05\"}")"

booking_id="$(printf '%s' "$booking" | sed -n 's/.*"id":\([0-9]*\).*/\1/p')"
test -n "$booking_id"

curl_json "$host/api/v1/users/1/bookings" -H "Authorization: Bearer $token" | grep -q '"active"'
curl_json -X DELETE "$host/api/v1/bookings/$booking_id" -H "Authorization: Bearer $token" | grep -q '"cancelled"'

echo "$register_response" >/dev/null
echo "smoke test passed"
