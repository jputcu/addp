#include "field.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <boost/asio.hpp>
#include <cstring>
#include <format>
#include <iomanip>
#include <iostream>

#include "types.hpp"
using namespace addp;

field::field(std::vector<std::byte>::const_iterator &iter, const std::vector<std::byte>::const_iterator &end) {
  struct header {
    field_type type{};
    uint8_t size{};
  };
  static_assert(sizeof(header) == 2);

  const auto remaining_len [[maybe_unused]] = static_cast<size_t>(std::distance(iter, end));
  if ( remaining_len < sizeof(header) )
    throw std::runtime_error("field too small");

  _type = ToFieldType(*iter++);
  const auto payload_len = std::to_integer<size_t>(*iter++);
  const auto total_field_len = payload_len + sizeof(header);
  if ( total_field_len > remaining_len )
    throw std::runtime_error("field too large");

  _payload = {&iter[0], payload_len};
  std::advance(iter, payload_len);
}

boost::span<const std::byte> field::payload_of_size(const size_t size) const {
  if (payload().size() != size)
    throw std::runtime_error(std::format("field 0x{:02x} has {} bytes, expected {}",
                                         static_cast<unsigned>(_type), payload().size(), size));
  return payload();
}

uint8_t field::as_uint8() const { return std::to_integer<uint8_t>(payload_of_size(1).front()); }

uint16_t field::as_uint16() const {
  std::array<std::byte, sizeof(uint16_t)> bytes;
  std::ranges::copy(payload_of_size(bytes.size()), bytes.begin());
  return ntohs(std::bit_cast<uint16_t>(bytes));
}

uint32_t field::as_uint32() const {
  std::array<std::byte, sizeof(uint32_t)> bytes;
  std::ranges::copy(payload_of_size(bytes.size()), bytes.begin());
  return ntohl(std::bit_cast<uint32_t>(bytes));
}

std::string_view field::as_string() const {
  return {reinterpret_cast<const char *>(payload().cbegin()),
          reinterpret_cast<const char *>(payload().cend())};
}

boost::asio::ip::address_v4 field::as_ip_address() const {
  boost::asio::ip::address_v4::bytes_type ip_bytes;
  std::ranges::transform(payload_of_size(ip_bytes.size()), ip_bytes.begin(),
                         [](auto b) { return std::to_integer<uint8_t>(b); });
  return boost::asio::ip::address_v4{ip_bytes};
}

guid field::as_guid() const {
  guid t;
  std::memcpy(&t, payload_of_size(sizeof(guid)).data(), sizeof(guid));
  return t;
}

mac_address field::as_mac_address() const {
  mac_address t;
  std::memcpy(&t, payload_of_size(sizeof(mac_address)).data(), sizeof(mac_address));
  return t;
}

std::variant<bool, unsigned, std::string_view, boost::asio::ip::address_v4,
             mac_address, guid, field::config_error, field::error_code, field::result_flag,
             boost::span<const std::byte>>
field::value() const {
  switch (type()) {
  case field_type::dhcp:
    return as_bool();
  case field_type::hw_type:
  case field_type::hw_rev:
  case field_type::serial_count:
  case field_type::unknown19:
    return unsigned{as_uint8()};
  case field_type::version:
    return unsigned{as_uint16()};
  case field_type::port:
  case field_type::ssl_port:
    return unsigned{as_uint32()};
  case field_type::name:
  case field_type::domain:
  case field_type::firmware:
  case field_type::result_msg:
  case field_type::device:
    return as_string();
  case field_type::ip_addr:
  case field_type::netmask:
  case field_type::gateway:
  case field_type::dns:
    return as_ip_address();
  case field_type::mac_addr:
    return as_mac_address();
  case field_type::device_id:
  case field_type::vendor:
    return as_guid();
  case field_type::conf_err_code:
    return as_config_error();
  case field_type::err_code:
    return as_error_code();
  case field_type::result_flag:
    return as_result_flag();
  case field_type::none:
    return _payload;
  }
  __builtin_unreachable();
}

std::ostream &field::value_str(std::ostream &os) const {
  struct Printer {
    std::ostream &os;
    void operator()(const bool b) const { os << (b ? "true" : "false"); }
    void operator()(const unsigned n) const { os << std::dec << n; }
    void operator()(const std::string_view s) const { os << std::quoted(s); }
    void operator()(boost::asio::ip::address_v4 const &ip) const { os << ip; }
    void operator()(const mac_address mac) const { os << mac; }
    void operator()(const guid g) const { os << g; }
    void operator()(const config_error e) const { os << std::dec << e; }
    void operator()(const error_code e) const { os << std::dec << e; }
    void operator()(const result_flag r) const { os << std::dec << r; }
    void operator()(const boost::span<const std::byte> s) const {
      for (const auto by : s)
        os << std::format(" {:02x}", std::to_integer<unsigned>(by));
    }
  };
  std::visit(Printer{os}, value());
  return os;
}

std::ostream &addp::operator<<(std::ostream &os, field::error_code ec) {
  switch (ec) {
  case field::EC_SUCCESS:
    os << "Success";
    break;
  case field::EC_AUTH:
    os << "Auth";
    break;
  case field::EC_INVALID:
    os << "Invalid";
    break;
  case field::EC_SAVE:
    os << "Save";
    break;
  default:
    os << std::format("Unknown (0x{:02x})", static_cast<unsigned>(ec));
    break;
  }
  return os;
}

std::ostream &addp::operator<<(std::ostream &os, field::result_flag fl) {
  switch (fl) {
  case field::RF_SUCCESS:
    os << "Success";
    break;
  case field::RF_ERROR:
    os << "Error";
    break;
  default:
    os << std::format("Unknown (0x{:02x})", static_cast<unsigned>(fl));
    break;
  }
  return os;
}

std::ostream &addp::operator<<(std::ostream &os, field::config_error error) {
  switch (error) {
  case field::config_error::no_error:
    os << "Success";
    break;
  case field::config_error::other_subnet:
    os << "Other subnet";
    break;
  default:
    os << std::format("Unknown (0x{:02x})", static_cast<unsigned>(error));
    break;
  }
  return os;
}

std::ostream &addp::operator<<(std::ostream &os, const field_type type) {
  switch (type) {
  case field_type::none:
    os << "None";
    break;
  case field_type::mac_addr:
    os << "MAC address";
    break;
  case field_type::ip_addr:
    os << "IP address";
    break;
  case field_type::netmask:
    os << "Netmask";
    break;
  case field_type::name:
    os << "Name";
    break;
  case field_type::domain:
    os << "Domain";
    break;
  case field_type::hw_type:
    os << "Hardware type";
    break;
  case field_type::hw_rev:
    os << "Hardware Revision";
    break;
  case field_type::firmware:
    os << "Firmware";
    break;
  case field_type::result_msg:
    os << "Result message";
    break;
  case field_type::result_flag:
    os << "Result flag";
    break;
  case field_type::gateway:
    os << "Gateway IP";
    break;
  case field_type::conf_err_code:
    os << "Configuration error code";
    break;
  case field_type::device:
    os << "Device";
    break;
  case field_type::port:
    os << "Port";
    break;
  case field_type::dns:
    os << "DNS IP";
    break;
  case field_type::dhcp:
    os << "DHCP enabled";
    break;
  case field_type::err_code:
    os << "Error code";
    break;
  case field_type::serial_count:
    os << "Serial port count";
    break;
  case field_type::ssl_port:
    os << "Encrypted port";
    break;
  case field_type::version:
    os << "Version ID";
    break;
  case field_type::vendor:
    os << "Vendor GUID";
    break;
  case field_type::device_id:
    os << "Device-ID";
    break;
  default:
    os << std::format("Unknown (0x{:02x})", static_cast<unsigned>(type));
    break;
  }
  return os;
}

std::ostream &addp::operator<<(std::ostream &os, const field &field) {
  os << field.type() << " = ";
  field.value_str(os);
  return os;
}
