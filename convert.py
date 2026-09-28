import sys

with open('english.txt', 'r') as f:
    words = [line.strip() for line in f if line.strip()]

with open('src/wallet/BIP39Wordlist.hpp', 'w') as f:
    f.write('#pragma once\n\n')
    f.write('#include <array>\n')
    f.write('#include <string_view>\n\n')
    f.write('namespace blockchain::wallet {\n\n')
    f.write('constexpr std::array<std::string_view, 2048> kBIP39Wordlist = {\n')
    for w in words:
        f.write(f'    "{w}",\n')
    f.write('};\n\n')
    f.write('} // namespace blockchain::wallet\n')
