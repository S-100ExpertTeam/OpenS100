#include "stdafx.h"
#include "F_CCOC.h"
#include "ISO8211Fuc.h"
#include "NonPrintableCharacter.h"

F_CCOC::F_CCOC()
{
	m_ccui = 1;
	m_ccix = 0;
	m_ncco = 0;
}

F_CCOC::F_CCOC(const F_CCOC& other)
{
	m_ccui = other.m_ccui;
	m_ccix = other.m_ccix;
	m_ncco = other.m_ncco;
}

F_CCOC::~F_CCOC()
{

}

F_CCOC F_CCOC::operator=(const F_CCOC& other)
{
	m_ccui = other.m_ccui;
	m_ccix = other.m_ccix;
	m_ncco = other.m_ncco;

	return *this;
}

int F_CCOC::GetSize()
{
	return 5;
}

void F_CCOC::ReadField(std::uint8_t*& buf)
{
	m_ccui = buf2uint(buf, 1);
	m_ccix = buf2uint(buf, 2);
	m_ncco = buf2uint(buf, 2);
}

bool F_CCOC::WriteField(s100::io::BinaryWriter* file)
{
	file->Write(&m_ccui, 1);
	file->Write(&m_ccix, 2);
	file->Write(&m_ncco, 2);

	file->Write(&NonPrintableCharacter::fieldTerminator, 1);

	return true;
}

int F_CCOC::GetFieldLength()
{
	int len = 0;
	len += 1;
	len += 2;
	len += 2;
	return ++len;
}

