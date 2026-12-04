#ifndef X_STRING_H
#define X_STRING_H
#include <cstring>
#include <cstdlib>
#include <iostream>



	class Xstring {
		friend std::ostream& operator<<(std::ostream& os, const Xstring& str);
	public:
		Xstring();
		Xstring(const char* s);
		Xstring(const Xstring& s);
		Xstring(Xstring&& str) noexcept;
		~Xstring();
	public:
		Xstring& operator=(const Xstring& other);
		Xstring& operator=(Xstring&& other);
		bool     operator>(const Xstring& other);
		Xstring& operator+=(const Xstring& other);
		Xstring  operator+(const Xstring& other);
		bool     operator==(const Xstring& other);
		char& operator[](size_t i);
	private:
		char* str_;
		size_t len_;

	};
#endif // !X_STRING_H

