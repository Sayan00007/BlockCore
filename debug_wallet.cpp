#include "blockcore/wallet/Wallet.hpp"
#include <iostream>

using namespace blockchain::wallet;

int main() {
    Wallet wallet;
    if (auto init = wallet.initializeNew(); !init) {
        std::cerr << "initializeNew error: " << static_cast<int>(init.error().code()) << " - " << init.error().message() << std::endl;
        return 1;
    }
    auto res = wallet.generateNewAddress();
    if (!res) {
        std::cerr << "generateNewAddress error: " << static_cast<int>(res.error().code()) << " - " << res.error().message() << std::endl;
    } else {
        std::cout << "Address generated." << std::endl;
    }
    return 0;
}
