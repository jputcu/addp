#include "action.hpp"

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <chrono>
#include <boost/format.hpp>
#include <exception>
#include <iostream>

using namespace addp;
namespace asio = boost::asio;

std::vector<response> action::run(request const &req) {
  m_responses.clear();
  _io_context.restart();
  _socket.open(asio::ip::udp::v4());
  _socket.bind(_listen_address);

  // The exchange ends the timer when it fails; the timer cancels the exchange when it expires
  asio::co_spawn(_io_context, exchange(req), [this](std::exception_ptr e) {
    _deadline.cancel();
    if (e)
      std::rethrow_exception(e);
  });
  if (_timeout_ms)
    asio::co_spawn(_io_context, expire(), asio::detached);

  try {
    _io_context.run();
  } catch (const boost::system::system_error &error) {
    std::cerr << boost::format("Error: %s (%d)\n") % error.code().message() % error.code().value();
    m_responses.clear();
  }

  _socket.close();
  return std::move(m_responses);
}

asio::awaitable<void> action::exchange(request const &req) {
  boost::system::error_code ec;
  // send request to multicast address
  const auto bytes_sent = co_await _socket.async_send_to(asio::buffer(req.raw()), _dest_address,
                                                         asio::redirect_error(asio::use_awaitable, ec));
  if (ec)
    std::cerr << "error: " << ec.value() << "(" << ec.message() << ")"
              << " sent: " << bytes_sent << "\n";

  for (;;) {
    const auto bytes_recvd = co_await _socket.async_receive_from(
        asio::buffer(_data), _sender_address, asio::redirect_error(asio::use_awaitable, ec));
    // timeout reached
    if (ec == asio::error::operation_aborted)
      co_return;
    // other errors (e.g. ICMP port unreachable on Windows) don't end the exchange
    if (ec)
      std::cerr << "error: " << ec.value() << "(" << ec.message() << ")"
                << " received: " << bytes_recvd << "\n";
    else if (bytes_recvd > 0)
      // For discovery, assume field_type::ip_addr matches sender IP
      m_responses.emplace_back(_data.data(), bytes_recvd);
  }
}

asio::awaitable<void> action::expire() {
  _deadline.expires_after(std::chrono::milliseconds(_timeout_ms));
  boost::system::error_code ec;
  co_await _deadline.async_wait(asio::redirect_error(asio::use_awaitable, ec));
  if (ec != asio::error::operation_aborted)
    _socket.cancel();
}
