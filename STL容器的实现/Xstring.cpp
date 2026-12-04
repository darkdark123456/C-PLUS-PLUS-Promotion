#include "Xstring.h"


Xstring::Xstring():str_(NULL),len_(0) {
	
}


Xstring::Xstring(const char* s){

	len_ = strlen(s);
	if (len_ == 0) return;
	this->str_ = (char*)malloc(sizeof(this->len_) + 1);
	if (this->str_)
	{
		strcpy(this->str_, s);
	}
	else
	{
		Xstring();
	}
	
}

Xstring::Xstring(const Xstring& other) {
	if (this == &other) {
		return;
	}
	if (!other.str_) {
		Xstring();
		return;
	}
	this->len_ = other.len_;
	this->str_ = (char*)malloc(sizeof(this->len_)+1);
	if(this->str_)
		strcpy(this->str_, other.str_);
	else
	{

		Xstring();//内存分配失败 使用默认的构造函数
	}
}


Xstring::Xstring(Xstring&& other) noexcept:str_(other.str_),len_(other.len_) {

	//确保移动后的other可以正常被析构

	other.str_ = NULL;
	other.len_ = 0;
}


Xstring::~Xstring() {

	if (this->str_) {
		free(this->str_);
	}
}

Xstring& Xstring::operator=(const Xstring& other) {
	if (this == &other) {
		return *this;
	}
	
	if (!other.str_) {
		return *this;
	}

	//内存保护机制 先分配内存，如果失败什么也不做
	//1 先分配内存空间
	char* ptr = (char*)malloc(strlen(other.str_) + 1);
	if (ptr) {
		//如果成功分配内存

		if (this->str_)
			//1先将原来绑定的对象释放
			free(this->str_);
		
		this->str_ = ptr;
		//2进行拷贝赋值
		strcpy(this->str_, other.str_);
		this->len_ = other.len_;
	}
	//3 如果malloc成功返回当前this指向的对象，状态已经改变
	//  如果malloc失败什么也不做，直接返回
	return *this;

}


Xstring& Xstring::operator=(Xstring&& other) {
	//确保移后源对象可正常析构

	if (this == &other)
		return *this;
	if (!other.str_)
		return *this;

	//1 如果原来的对象存在内存要先进行释放
	if (this->str_)
		free(this->str_);

	//2 让当前this指向的对象接管右值的空间
	this->str_ = other.str_;
	this->len_ = other.len_;


	//3 将移后源对象中的成员置空，确保可正常析构
	other.str_ = NULL;
	other.len_ = 0;

	return *this;
}


char& Xstring::operator[](size_t i) {
	if (!this->str_)
		throw std::runtime_error("不能对空字符串获取下标");
	if (i >= this->len_)
		throw std::out_of_range("下标越界异常");
	return *(this->str_ + i);
}


bool Xstring::operator>(const Xstring& other) {
	if (!this->str_ && !other.str_)
		return false;

	return other.len_ > this->len_;
}


bool Xstring::operator==(const Xstring& other) {
	if (!this->str_ && other.str_)
		return true;
	return this->len_ == other.len_;
}



Xstring& Xstring::operator+=(const Xstring& other) {
	if (!other.str_) {
		return *this;
	}
	//两个字符连接
	
	this->str_=(char*)realloc(this->str_, this->len_ + other.len_+1);
	strcat(this->str_ + this->len_, other.str_);
	this->len_ += other.len_;
	return *this;
}


Xstring  Xstring::operator+(const Xstring& other) {
	if (this == &other) {
		return *this;
	}
	if (!other.str_)
		return *this;
	size_t len = other.len_ + this->len_;
	char* ptr_ = (char*)malloc(sizeof(len)+1);
	if (ptr_) {
		strcat(ptr_, this->str_);
		strcat(ptr_ + this->len_, other.str_);
		Xstring tmp_str(ptr_);
		tmp_str.len_ = len;
		return tmp_str;
	}
	return Xstring();
}


