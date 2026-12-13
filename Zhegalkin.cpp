#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <iostream>
#include <stdexcept>
#include <exception>

static int hexVal(char c) {
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

static std::string stripPrefix(const std::string& s) {
	if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
		return s.substr(2);
	return s;
}

int main() {
	std::ios::sync_with_stdio(false);
	std::cin.tie(nullptr);

	std::cout << "Zhegalkin polynomial builder\n";
	std::cout << "Input format:\n";
	std::cout << "  <hex>        truth table in hex (n auto-detected)\n";
	std::cout << "  <n>:<hex>    n variables explicitly\n";
	std::cout << "  q            quit\n";
	std::cout << "Bit i of hex = f(i).  x1 = bit0, x2 = bit1, ...\n\n";

	std::string input;
	for (;;) {
		std::cout << "> " << std::flush;
		if (!(std::cin >> input)) break;
		if (input == "q" || input == "Q") break;

		try {
			std::string s = input;
			int n = -1;
			bool explicitN = false;

			std::size_t colon = s.find(':');
			if (colon != std::string::npos) {
				std::string nStr = s.substr(0, colon);
				s = s.substr(colon + 1);
				if (nStr.empty()) throw std::runtime_error("empty n");
				n = 0;
				for (std::size_t i = 0; i < nStr.size(); ++i) {
					if (nStr[i] < '0' || nStr[i] > '9')
						throw std::runtime_error("bad n: " + nStr);
					n = n * 10 + (nStr[i] - '0');
					if (n > 30) throw std::runtime_error("n too large");
				}
				explicitN = true;
			}

			s = stripPrefix(s);
			if (s.empty()) throw std::runtime_error("empty hex");

			for (std::size_t i = 0; i < s.size(); ++i) {
				if (hexVal(s[i]) < 0)
					throw std::runtime_error(std::string("not a hex digit: ") + s[i]);
			}

			if (!explicitN) {
				std::size_t totalBits = s.size() * 4;
				n = 0;
				while ((std::size_t(1) << n) < totalBits) ++n;
			}
			std::size_t N = std::size_t(1) << n;

			if (s.size() * 4 > N) {
				for (std::size_t idx = N; idx < s.size() * 4; ++idx) {
					std::size_t digit = idx / 4;
					int bitPos = static_cast<int>(idx % 4);
					int v = hexVal(s[s.size() - 1 - digit]);
					if ((v >> bitPos) & 1)
						throw std::runtime_error("hex has 1-bits beyond 2^n");
				}
			}

			// Truth table: a[k] = f(k), little bit of hex-number — f(0).
			std::vector<std::uint8_t> a(N, 0);
			for (std::size_t idx = 0; idx < N; ++idx) {
				std::size_t digit = idx / 4;
				int bitPos = static_cast<int>(idx % 4);
				if (digit < s.size()) {
					int v = hexVal(s[s.size() - 1 - digit]);
					a[idx] = static_cast<std::uint8_t>((v >> bitPos) & 1);
				}
			}

			// Mobius transformation in GF(2) -> Zhegalkin coeffs
			for (int i = 0; i < n; ++i) {
				std::size_t bit = std::size_t(1) << i;
				for (std::size_t mask = 0; mask < N; ++mask) {
					if (mask & bit) {
						a[mask] = static_cast<std::uint8_t>(a[mask] ^ a[mask ^ bit]);
					}
				}
			}

			std::cout << "n = " << n << ", f = ";
			bool firstTerm = true;
			for (std::size_t mask = 0; mask < N; ++mask) {
				if (!a[mask]) continue;
				if (!firstTerm) std::cout << " + ";
				firstTerm = false;
				if (mask == 0) {
					std::cout << "1";
				}
				else {
					bool firstVar = true;
					for (int i = 0; i < n; ++i) {
						if (mask & (std::size_t(1) << i)) {
							if (!firstVar) std::cout << "*";
							firstVar = false;
							std::cout << "x" << (i + 1);
						}
					}
				}
			}
			if (firstTerm) std::cout << "0";
			std::cout << "\n";
		}
		catch (const std::exception& e) {
			std::cerr << "Error: " << e.what() << "\n";
		}
	}

	return 0;
}