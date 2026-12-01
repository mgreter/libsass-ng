/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
/* encode.hpp - c source to a base64 encoding algorithm implementation       */
/* Part of the libb64 project, and has been placed in the public domain.     */
/* For details, see http://sourceforge.net/projects/libb64                   */
/*****************************************************************************/

#ifndef BASE64_ENCODE_HPP
#define BASE64_ENCODE_HPP

#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include "cencode.hpp"

#ifndef BASE64_BUFFERSIZE
#define BASE64_BUFFERSIZE 255
#endif

namespace base64
{
	struct encoder
	{
		base64_encodestate _state;
		int _buffersize;

		encoder(int buffersize_in = BASE64_BUFFERSIZE)
		: _buffersize(buffersize_in)
		{
			base64_init_encodestate(&_state);
		}

		int encode(char value_in)
		{
			return base64_encode_value(value_in);
		}

		int encode(const char* code_in, const int length_in, char* plaintext_out)
		{
			return base64_encode_block(code_in, length_in, plaintext_out, &_state);
		}

		int encode_end(char* plaintext_out)
		{
			return base64_encode_blockend(plaintext_out, &_state);
		}

		void encode(std::istream& istream_in, std::ostream& ostream_in)
		{
			if (_buffersize <= 0 || _buffersize > (std::numeric_limits<int>::max)() / 2)
				throw std::invalid_argument("Invalid base64 buffer size");
			base64_init_encodestate(&_state);
			const size_t N = static_cast<size_t>(_buffersize);
			std::unique_ptr<char[]> plaintext(new char[N]);
			std::unique_ptr<char[]> code(new char[N < 2 ? 4 : N * 2]);
			int plainlength;
			int codelength;

			do
			{
				istream_in.read(plaintext.get(), static_cast<std::streamsize>(_buffersize));
				plainlength = static_cast<int>(istream_in.gcount());
				//
				codelength = encode(plaintext.get(), plainlength, code.get());
				ostream_in.write(code.get(), codelength);
			}
			while (istream_in.good() && plainlength > 0);

			codelength = encode_end(code.get());
			ostream_in.write(code.get(), codelength);
			//
			base64_init_encodestate(&_state);
		}
	};

} // namespace base64

#endif // BASE64_ENCODE_H

