#include <algorithm>
#include <cctype>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include <userver/components/component.hpp>
#include <userver/components/component_context.hpp>
#include <userver/components/minimal_server_component_list.hpp>
#include <userver/concurrent/variable.hpp>
#include <userver/formats/json.hpp>
#include <userver/formats/json/value_builder.hpp>
#include <userver/http/content_type.hpp>
#include <userver/server/handlers/auth/auth_checker_base.hpp>
#include <userver/server/handlers/auth/auth_checker_factory.hpp>
#include <userver/server/handlers/auth/handler_auth_config.hpp>
#include <userver/server/handlers/http_handler_base.hpp>
#include <userver/server/http/http_status.hpp>
#include <userver/server/request/request_context.hpp>
#include <userver/utils/daemon_run.hpp>

using namespace userver;

namespace booking {

namespace json = formats::json;
namespace server_http = server::http;

struct User {
    int id{};
    std::string login;
    std::string password;
    std::string first_name;
    std::string last_name;
};

struct Hotel {
    int id{};
    std::string title;
    std::string city;
    std::string address;
    int rooms{};
};

struct Booking {
    int id{};
    int user_id{};
    int hotel_id{};
    std::string date_from;
    std::string date_to;
    std::string status{"active"};
};

json::Value Error(std::string message) {
    json::ValueBuilder body;
    body["error"] = std::move(message);
    return body.ExtractValue();
}

std::string GetString(const json::Value& body, const std::string& name) {
    if (!body.HasMember(name) || body[name].IsNull()) return {};
    return body[name].As<std::string>();
}

int GetInt(const json::Value& body, const std::string& name) {
    if (!body.HasMember(name) || body[name].IsNull()) return 0;
    return body[name].As<int>();
}

std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

json::Value ToJson(const User& user) {
    json::ValueBuilder item;
    item["id"] = user.id;
    item["login"] = user.login;
    item["first_name"] = user.first_name;
    item["last_name"] = user.last_name;
    return item.ExtractValue();
}

json::Value ToJson(const Hotel& hotel) {
    json::ValueBuilder item;
    item["id"] = hotel.id;
    item["title"] = hotel.title;
    item["city"] = hotel.city;
    item["address"] = hotel.address;
    item["rooms"] = hotel.rooms;
    return item.ExtractValue();
}

json::Value ToJson(const Booking& booking) {
    json::ValueBuilder item;
    item["id"] = booking.id;
    item["user_id"] = booking.user_id;
    item["hotel_id"] = booking.hotel_id;
    item["date_from"] = booking.date_from;
    item["date_to"] = booking.date_to;
    item["status"] = booking.status;
    return item.ExtractValue();
}

struct State {
    int next_user_id{1};
    int next_hotel_id{1};
    int next_booking_id{1};
    int next_token_id{1};
    std::unordered_map<int, User> users;
    std::unordered_map<int, Hotel> hotels;
    std::unordered_map<int, Booking> bookings;
    std::unordered_map<std::string, int> user_by_login;
    std::unordered_map<std::string, int> user_by_token;
};

class Storage final : public components::LoggableComponentBase {
public:
    static constexpr std::string_view kName = "booking-storage";

    using components::LoggableComponentBase::LoggableComponentBase;

    std::optional<User> AddUser(const json::Value& body) {
        const auto login = GetString(body, "login");
        const auto password = GetString(body, "password");
        if (login.empty() || password.empty()) return std::nullopt;

        auto data = state_.Lock();
        if (data->user_by_login.count(login)) return std::nullopt;

        User user;
        user.id = data->next_user_id++;
        user.login = login;
        user.password = password;
        user.first_name = GetString(body, "first_name");
        user.last_name = GetString(body, "last_name");
        data->user_by_login[user.login] = user.id;
        data->users[user.id] = user;
        return user;
    }

    std::optional<std::string> Login(const json::Value& body) {
        const auto login = GetString(body, "login");
        const auto password = GetString(body, "password");

        auto data = state_.Lock();
        const auto index_it = data->user_by_login.find(login);
        if (index_it == data->user_by_login.end()) return std::nullopt;

        const auto user_it = data->users.find(index_it->second);
        if (user_it == data->users.end() || user_it->second.password != password) {
            return std::nullopt;
        }

        const auto token = "token-" + std::to_string(user_it->second.id) + "-" +
                           std::to_string(data->next_token_id++);
        data->user_by_token[token] = user_it->second.id;
        return token;
    }

    bool HasToken(const std::string& token) const {
        const auto data = state_.Lock();
        return data->user_by_token.count(token) != 0;
    }

    std::vector<User> FindUsers(const std::string& login, const std::string& name) const {
        std::vector<User> result;
        const auto lowered_name = Lower(name);

        const auto data = state_.Lock();
        for (const auto& [id, user] : data->users) {
            if (!login.empty() && user.login != login) continue;
            const auto full_name = Lower(user.first_name + " " + user.last_name);
            if (!lowered_name.empty() && full_name.find(lowered_name) == std::string::npos) continue;
            result.push_back(user);
        }
        return result;
    }

    std::optional<Hotel> AddHotel(const json::Value& body) {
        Hotel hotel;
        hotel.title = GetString(body, "title");
        hotel.city = GetString(body, "city");
        hotel.address = GetString(body, "address");
        hotel.rooms = GetInt(body, "rooms");
        if (hotel.title.empty() || hotel.city.empty() || hotel.rooms <= 0) return std::nullopt;

        auto data = state_.Lock();
        hotel.id = data->next_hotel_id++;
        data->hotels[hotel.id] = hotel;
        return hotel;
    }

    std::vector<Hotel> FindHotels(const std::string& city) const {
        std::vector<Hotel> result;
        const auto lowered_city = Lower(city);
        const auto data = state_.Lock();
        for (const auto& [id, hotel] : data->hotels) {
            if (!lowered_city.empty() && Lower(hotel.city) != lowered_city) continue;
            result.push_back(hotel);
        }
        return result;
    }

    std::optional<Booking> AddBooking(const json::Value& body) {
        Booking booking;
        booking.user_id = GetInt(body, "user_id");
        booking.hotel_id = GetInt(body, "hotel_id");
        booking.date_from = GetString(body, "date_from");
        booking.date_to = GetString(body, "date_to");
        if (booking.user_id <= 0 || booking.hotel_id <= 0 ||
            booking.date_from.empty() || booking.date_to.empty()) {
            return std::nullopt;
        }

        auto data = state_.Lock();
        if (!data->users.count(booking.user_id) || !data->hotels.count(booking.hotel_id)) {
            return std::nullopt;
        }

        booking.id = data->next_booking_id++;
        data->bookings[booking.id] = booking;
        return booking;
    }

    std::vector<Booking> UserBookings(int user_id) const {
        std::vector<Booking> result;
        const auto data = state_.Lock();
        for (const auto& [id, booking] : data->bookings) {
            if (booking.user_id == user_id) result.push_back(booking);
        }
        return result;
    }

    std::optional<Booking> CancelBooking(int booking_id) {
        auto data = state_.Lock();
        auto it = data->bookings.find(booking_id);
        if (it == data->bookings.end()) return std::nullopt;
        it->second.status = "cancelled";
        return it->second;
    }

private:
    mutable concurrent::Variable<State> state_;
};

std::string ToResponse(server_http::HttpRequest& request, server_http::HttpStatus status, json::Value body) {
    request.GetHttpResponse().SetStatus(status);
    request.GetHttpResponse().SetContentType(http::content_type::kApplicationJson);
    return json::ToString(body);
}

json::Value BodyJson(const server_http::HttpRequest& request) {
    const auto& body = request.RequestBody();
    if (body.empty()) return json::FromString("{}");
    return json::FromString(body);
}

json::Value ArrayOf(const std::vector<User>& users) {
    json::ValueBuilder result(formats::common::Type::kArray);
    for (const auto& user : users) result.PushBack(ToJson(user));
    return result.ExtractValue();
}

json::Value ArrayOf(const std::vector<Hotel>& hotels) {
    json::ValueBuilder result(formats::common::Type::kArray);
    for (const auto& hotel : hotels) result.PushBack(ToJson(hotel));
    return result.ExtractValue();
}

json::Value ArrayOf(const std::vector<Booking>& bookings) {
    json::ValueBuilder result(formats::common::Type::kArray);
    for (const auto& booking : bookings) result.PushBack(ToJson(booking));
    return result.ExtractValue();
}

int PathInt(const server_http::HttpRequest& request, const std::string& name) {
    try {
        return std::stoi(request.GetPathArg(name));
    } catch (const std::exception&) {
        return 0;
    }
}

class RegisterHandler final : public server::handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "handler-register";

    RegisterHandler(const components::ComponentConfig& config,
                    const components::ComponentContext& context)
        : HttpHandlerBase(config, context),
          storage_(context.FindComponent<Storage>()) {}

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        const auto user = storage_.AddUser(BodyJson(request));
        if (!user) {
            return ToResponse(request, server_http::HttpStatus::kConflict,
                              Error("login already exists or required fields are empty"));
        }
        return ToResponse(request, server_http::HttpStatus::kCreated, ToJson(*user));
    }

private:
    Storage& storage_;
};

class LoginHandler final : public server::handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "handler-login";

    LoginHandler(const components::ComponentConfig& config,
                 const components::ComponentContext& context)
        : HttpHandlerBase(config, context),
          storage_(context.FindComponent<Storage>()) {}

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        const auto token = storage_.Login(BodyJson(request));
        if (!token) {
            return ToResponse(request, server_http::HttpStatus::kUnauthorized,
                              Error("invalid login or password"));
        }
        json::ValueBuilder body;
        body["token"] = *token;
        return ToResponse(request, server_http::HttpStatus::kOk, body.ExtractValue());
    }

private:
    Storage& storage_;
};

class UsersHandler final : public server::handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "handler-users";

    UsersHandler(const components::ComponentConfig& config,
                 const components::ComponentContext& context)
        : HttpHandlerBase(config, context),
          storage_(context.FindComponent<Storage>()) {}

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        const auto users = storage_.FindUsers(request.GetArg("login"), request.GetArg("name"));
        return ToResponse(request, server_http::HttpStatus::kOk, ArrayOf(users));
    }

private:
    Storage& storage_;
};

class HotelsListHandler final : public server::handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "handler-hotels-list";

    HotelsListHandler(const components::ComponentConfig& config,
                      const components::ComponentContext& context)
        : HttpHandlerBase(config, context),
          storage_(context.FindComponent<Storage>()) {}

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        return ToResponse(request, server_http::HttpStatus::kOk,
                          ArrayOf(storage_.FindHotels(request.GetArg("city"))));
    }

private:
    Storage& storage_;
};

class HotelsCreateHandler final : public server::handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "handler-hotels-create";

    HotelsCreateHandler(const components::ComponentConfig& config,
                        const components::ComponentContext& context)
        : HttpHandlerBase(config, context),
          storage_(context.FindComponent<Storage>()) {}

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        const auto hotel = storage_.AddHotel(BodyJson(request));
        if (!hotel) {
            return ToResponse(request, server_http::HttpStatus::kBadRequest,
                              Error("title, city and positive rooms value are required"));
        }
        return ToResponse(request, server_http::HttpStatus::kCreated, ToJson(*hotel));
    }

private:
    Storage& storage_;
};

class BookingsHandler final : public server::handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "handler-bookings";

    BookingsHandler(const components::ComponentConfig& config,
                    const components::ComponentContext& context)
        : HttpHandlerBase(config, context),
          storage_(context.FindComponent<Storage>()) {}

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        const auto booking = storage_.AddBooking(BodyJson(request));
        if (!booking) {
            return ToResponse(request, server_http::HttpStatus::kBadRequest,
                              Error("valid user_id, hotel_id and dates are required"));
        }
        return ToResponse(request, server_http::HttpStatus::kCreated, ToJson(*booking));
    }

private:
    Storage& storage_;
};

class UserBookingsHandler final : public server::handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "handler-user-bookings";

    UserBookingsHandler(const components::ComponentConfig& config,
                        const components::ComponentContext& context)
        : HttpHandlerBase(config, context),
          storage_(context.FindComponent<Storage>()) {}

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        const auto user_id = PathInt(request, "user_id");
        if (user_id <= 0) {
            return ToResponse(request, server_http::HttpStatus::kBadRequest, Error("invalid user_id"));
        }
        return ToResponse(request, server_http::HttpStatus::kOk, ArrayOf(storage_.UserBookings(user_id)));
    }

private:
    Storage& storage_;
};

class BookingCancelHandler final : public server::handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "handler-booking-cancel";

    BookingCancelHandler(const components::ComponentConfig& config,
                         const components::ComponentContext& context)
        : HttpHandlerBase(config, context),
          storage_(context.FindComponent<Storage>()) {}

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        const auto booking = storage_.CancelBooking(PathInt(request, "booking_id"));
        if (!booking) {
            return ToResponse(request, server_http::HttpStatus::kNotFound, Error("booking not found"));
        }
        return ToResponse(request, server_http::HttpStatus::kOk, ToJson(*booking));
    }

private:
    Storage& storage_;
};

class BearerChecker final : public server::handlers::auth::AuthCheckerBase {
public:
    explicit BearerChecker(const Storage& storage) : storage_(storage) {}

    bool SupportsUserAuth() const noexcept override { return true; }

    server::handlers::auth::AuthCheckResult CheckAuth(
        const server_http::HttpRequest& request,
        server::request::RequestContext&) const override {
        const auto auth = request.GetHeader("Authorization");
        const std::string prefix = "Bearer ";
        if (auth.rfind(prefix, 0) != 0) {
            return {server::handlers::auth::AuthCheckResult::Status::kForbidden, {}};
        }
        const auto token = auth.substr(prefix.size());
        if (!storage_.HasToken(token)) {
            return {server::handlers::auth::AuthCheckResult::Status::kForbidden, {}};
        }
        return {server::handlers::auth::AuthCheckResult::Status::kOk, {}};
    }

private:
    const Storage& storage_;
};

class BearerCheckerFactory final : public server::handlers::auth::AuthCheckerFactoryBase {
public:
    static constexpr std::string_view kAuthType = "bearer";

    explicit BearerCheckerFactory(const components::ComponentContext& context)
        : storage_(context.FindComponent<Storage>()) {}

    server::handlers::auth::AuthCheckerBasePtr MakeAuthChecker(
        const server::handlers::auth::HandlerAuthConfig&) const override {
        return std::make_shared<BearerChecker>(storage_);
    }

private:
    const Storage& storage_;
};

}  // namespace booking

int main(int argc, char* argv[]) {
    server::handlers::auth::RegisterAuthCheckerFactory<booking::BearerCheckerFactory>();

    auto components = components::MinimalServerComponentList()
        .Append<booking::Storage>()
        .Append<booking::RegisterHandler>()
        .Append<booking::LoginHandler>()
        .Append<booking::UsersHandler>()
        .Append<booking::HotelsListHandler>()
        .Append<booking::HotelsCreateHandler>()
        .Append<booking::BookingsHandler>()
        .Append<booking::UserBookingsHandler>()
        .Append<booking::BookingCancelHandler>();

    return utils::DaemonMain(argc, argv, components);
}
