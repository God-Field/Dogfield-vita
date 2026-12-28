#pragma once

namespace gf {

/**
 * The semaphores, mutexes and event flags of the app and its libraries. A real console refuses more than about 2000 at a time, and
 * then whoever wants a lock fails: OpenSSL called it bad certificates, too little randomness, or no context.
 */
struct KernelObjects {
    int alive, refused;
};
KernelObjects kernelObjects();

} // namespace gf
