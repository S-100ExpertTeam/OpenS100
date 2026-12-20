#include "stdafx.h"
#include "F_C3IT.h"
#include "ISO8211Fuc.h"
#include "NonPrintableCharacter.h"

F_C3IT::F_C3IT()
{
	m_ycoo = 0;
	m_xcoo = 0;
	m_zcoo = 0;
}

F_C3IT::F_C3IT(const F_C3IT& other)
{
	m_vcid = other.m_vcid;
	m_ycoo = other.m_ycoo;
	m_xcoo = other.m_xcoo;
	m_zcoo = other.m_zcoo;
}

F_C3IT::~F_C3IT()
{

}

int F_C3IT::GetSize()
{
	return 13;
}

F_C3IT F_C3IT::operator=(const F_C3IT& other)
{
	m_vcid = other.m_vcid;
	m_ycoo = other.m_ycoo;
	m_xcoo = other.m_xcoo;
	m_zcoo = other.m_zcoo;

	return *this;
}

void F_C3IT::ReadField(std::uint8_t*& buf)
{
	m_vcid = *(buf++);
	m_ycoo = buf2int(buf, 4);
	m_xcoo = buf2int(buf, 4);
	m_zcoo = buf2int(buf, 4);
}

bool F_C3IT::WriteField(s100::io::BinaryWriter* file)
{
	file->Write(&m_vcid, 1);
	file->Write(&m_ycoo, 4);
	file->Write(&m_xcoo, 4);
	file->Write(&m_zcoo, 4);

	file->Write(&NonPrintableCharacter::fieldTerminator, 1);

	return true;
}

int F_C3IT::GetFieldLength()
{
	int len = 0;
	len += F_C3IT::GetSize();
	return ++len;
}


