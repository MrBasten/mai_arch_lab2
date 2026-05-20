#!/usr/bin/env bash
set -euo pipefail

host="${HOST:-http://localhost:8080}"
suffix="$(date +%s)"
login="ivan_${suffix}"
city="Saint Petersburg"

curl_json() {
  curl -sS "$@" -H 'Content-Type: application/json'
}

echo "1. Register user"
register_response="$(curl_json -X POST "$host/api/v1/auth/register" -d "{
  \"login\": \"${login}\",
  \"password\": \"pass\",
  \"first_name\": \"Ivan\",
  \"last_name\": \"Petrov\"
}")"
echo "$register_response"

user_id="$(printf '%s' "$register_response" | sed -n 's/.*"id":\([0-9][0-9]*\).*/\1/p')"
if [ -z "$user_id" ]; then
  echo "could not get user id" >&2
  exit 1
fi

echo
echo "2. Login"
login_response="$(curl_json -X POST "$host/api/v1/auth/login" -d "{
  \"login\": \"${login}\",
  \"password\": \"pass\"
}")"
echo "$login_response"

token="$(printf '%s' "$login_response" | sed -n 's/.*"token":"\([^"]*\)".*/\1/p')"
if [ -z "$token" ]; then
  echo "could not get token" >&2
  exit 1
fi

echo
echo "3. Create hotel"
hotel_response="$(curl_json -X POST "$host/api/v1/hotels" \
  -H "Authorization: Bearer $token" \
  -d "{
    \"title\": \"Nevsky Hotel ${suffix}\",
    \"city\": \"${city}\",
    \"address\": \"Nevsky 10\",
    \"rooms\": 12
  }")"
echo "$hotel_response"

hotel_id="$(printf '%s' "$hotel_response" | sed -n 's/.*"id":\([0-9][0-9]*\).*/\1/p')"
if [ -z "$hotel_id" ]; then
  echo "could not get hotel id" >&2
  exit 1
fi

echo
echo "4. Search hotels by city"
hotels_response="$(curl_json "$host/api/v1/hotels?city=Saint%20Petersburg")"
echo "$hotels_response"
printf '%s' "$hotels_response" | grep -q "Nevsky Hotel ${suffix}"

echo
echo "5. Create booking"
booking_response="$(curl_json -X POST "$host/api/v1/bookings" \
  -H "Authorization: Bearer $token" \
  -d "{
    \"user_id\": ${user_id},
    \"hotel_id\": ${hotel_id},
    \"date_from\": \"2026-06-01\",
    \"date_to\": \"2026-06-05\"
  }")"
echo "$booking_response"

booking_id="$(printf '%s' "$booking_response" | sed -n 's/.*"id":\([0-9][0-9]*\).*/\1/p')"
if [ -z "$booking_id" ]; then
  echo "could not get booking id" >&2
  exit 1
fi

echo
echo "6. Get user bookings"
bookings_response="$(curl_json "$host/api/v1/users/${user_id}/bookings" \
  -H "Authorization: Bearer $token")"
echo "$bookings_response"
printf '%s' "$bookings_response" | grep -q '"active"'

echo
echo "7. Cancel booking"
cancel_response="$(curl_json -X DELETE "$host/api/v1/bookings/${booking_id}" \
  -H "Authorization: Bearer $token")"
echo "$cancel_response"
printf '%s' "$cancel_response" | grep -q '"cancelled"'

echo
echo "full flow passed"
