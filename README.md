# Система бронирования отелей - REST API

Лабораторная работа реализует REST API для системы бронирования отелей. Сервис написан на C++ с использованием Yandex Userver, данные хранятся в памяти процесса.

## Запуск

```bash
docker compose up --build
```

API будет доступен на:

```text
http://localhost:8080
```
## Стек

- **C++17 + Yandex Userver** - HTTP API и обработчики.
- **In-memory storage** - `std::map` под пользователей, отели, бронирования и токены.
- **Bearer token** - простая аутентификация для защищенных endpoint-ов.
- **OpenAPI 3.0** - спецификация API.
- **Docker Compose** - сборка и запуск сервиса.

## Состав работы

| Метод | Путь | Описание | Auth |
|---|---|---|---|
| `POST` | `/api/v1/auth/register` | Регистрация пользователя | нет |
| `POST` | `/api/v1/auth/login` | Логин, выдача bearer-токена | нет |
| `GET` | `/api/v1/users?login=...` | Поиск пользователя по логину | нет |
| `GET` | `/api/v1/users?name=...` | Поиск по имени или фамилии | нет |
| `POST` | `/api/v1/hotels` | Создание отеля | да |
| `GET` | `/api/v1/hotels` | Список отелей | нет |
| `GET` | `/api/v1/hotels?city=...` | Поиск отелей по городу | нет |
| `POST` | `/api/v1/bookings` | Создание бронирования | да |
| `GET` | `/api/v1/users/{id}/bookings` | Бронирования пользователя | да |
| `DELETE` | `/api/v1/bookings/{id}` | Отмена бронирования | да |

OpenAPI-спецификация находится в [`openapi.yaml`](./openapi.yaml).

## Тесты

`full_flow.sh` проходит основной сценарий: регистрация, логин, создание отеля, поиск отеля, создание бронирования, просмотр броней пользователя и отмена.

```bash
bash tests/smoke.sh
bash tests/check_hotels.sh
bash tests/full_flow.sh
```

Из docker-сети:

```bash
docker run --rm --network lab_2_default -e HOST=http://booking-api:8080 -v "${PWD}/tests:/tests" curlimages/curl:8.11.1 sh /tests/check_hotels.sh
docker run --rm --network lab_2_default -e HOST=http://booking-api:8080 -v "${PWD}/tests:/tests" curlimages/curl:8.11.1 sh /tests/full_flow.sh
```

## Файлы

- `src/main.cpp` - сервис, DTO, storage и HTTP handlers.
- `config/static_config.yaml` - конфиг userver.
- `openapi.yaml` - описание API.
- `Dockerfile` - сборка образа.
- `docker-compose.yaml` - запуск API.
- `tests/` - smoke и end-to-end проверки через curl.

