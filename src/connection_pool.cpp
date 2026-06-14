#include <godot_cpp/variant/string.hpp>
#include "connection_pool.h"
#include <godot_cpp/variant/utility_functions.hpp>
// Plugin debug logging — silenced by default (was spamming every query/SQL to
// the console). Flip PG_VERBOSE to 1 to restore it.
#ifndef PG_LOG
#define PG_VERBOSE 0
#if PG_VERBOSE
#define PG_LOG(...) UtilityFunctions::print(__VA_ARGS__)
#else
#define PG_LOG(...) ((void)0)
#endif
#endif


namespace godot {

ConnectionPool::ConnectionPool(const String& p_connection_string, int p_pool_size) :
    connection_string(p_connection_string),
    pool_size(p_pool_size) {

    PG_LOG("Initializing connection pool with size: ", pool_size);
    for (int i = 0; i < pool_size; ++i) {
        try {
            pqxx::connection* conn = new pqxx::connection(connection_string.utf8().get_data());
            if (conn->is_open()) {
                connections.push(conn);
                PG_LOG("Connection created and added to pool.");
            } else {
                PG_LOG("Failed to create connection.");
                delete conn;
            }
        } catch (const std::exception& e) {
            PG_LOG("Exception creating connection: ", e.what());
        }
    }
    PG_LOG("Connection pool initialized.");
}

ConnectionPool::~ConnectionPool() {
    shutdown();
}

pqxx::connection* ConnectionPool::acquire() {
    std::unique_lock<std::mutex> lock(mutex);
    condition.wait(lock, [this]{ return !connections.empty() || shutting_down; });
    if (shutting_down && connections.empty()) {
        return nullptr;
    }
    pqxx::connection* conn = connections.front();
    connections.pop();
    PG_LOG("Connection acquired from pool. Pool size: ", (int)connections.size());
    return conn;
}

void ConnectionPool::release(pqxx::connection* connection) {
    std::lock_guard<std::mutex> lock(mutex);
    connections.push(connection);
    PG_LOG("Connection released to pool. Pool size: ", (int)connections.size());
    condition.notify_one();
}

void ConnectionPool::shutdown() {
    PG_LOG("Shutting down connection pool.");
    shutting_down = true;
    condition.notify_all();
    std::lock_guard<std::mutex> lock(mutex);
    while (!connections.empty()) {
        pqxx::connection* conn = connections.front();
        connections.pop();
        if (conn) {
            PG_LOG("Deleting connection.");
            delete conn;
        }
    }
    PG_LOG("Connection pool shut down.");
}

}