#include <fstream>
#include <iomanip>
#include <iostream>
#include <array>
#include <string>
#include <map>
#include <unordered_map>

// define to allow newer unicode standard than C compliant
// @note: by default Unicode version used by C-standard is 5.1.0, but some codepoints are not defined?
//#define WCTYPE_NO_STRICT
// define to use microsoft-based wctype flags
//#define WCTYPE_MS_COMPATIBLE

using namespace std::literals;

constexpr const char* arrAphaNumbericLUT = "0123456789ABCDEF";

// declare type flags
#ifdef WCTYPE_MS_COMPATIBLE
using WideCharacterTypeFlags_t = std::uint16_t;
#else
using WideCharacterTypeFlags_t = std::uint8_t;
#endif
enum EWideCharacterTypeFlags : WideCharacterTypeFlags_t
{
#ifdef WCTYPE_MS_COMPATIBLE
	// microsoft-compatible
	TYPE_UPPER = _UPPER,
	TYPE_LOWER = _LOWER,
	TYPE_DIGIT = _DIGIT,
	TYPE_SPACE = _SPACE,
	TYPE_PUNCT = _PUNCT,
	TYPE_CONTROL = _CONTROL,
	TYPE_BLANK = _BLANK,
	TYPE_HEX = _HEX,
	TYPE_ALPHA = _ALPHA & ~(_UPPER | _LOWER)
#else
	TYPE_CONTROL = 0x01,
	TYPE_SPACE = 0x02,
	TYPE_BLANK = 0x04,
	TYPE_PUNCT = 0x08,
	TYPE_DIGIT = 0x10,
	TYPE_LOWER = 0x20,
	TYPE_UPPER = 0x40,
	TYPE_ALPHA = 0x80
#endif
};

static std::unordered_map<std::string_view, WideCharacterTypeFlags_t> mapUnicodeCategories =
{
	// normative
	{ "Lu", TYPE_ALPHA | TYPE_UPPER }, // letter, uppercase
	{ "Ll", TYPE_ALPHA | TYPE_LOWER }, // letter, lowercase
	{ "Lt", TYPE_ALPHA | TYPE_UPPER | TYPE_LOWER }, // letter, titlecase
	{ "Mn", 0U }, // mark, non-spacing
	{ "Mc", 0U }, // mark, spacing combining
	{ "Me", 0U }, // mark, enclosing
	{ "Nd", TYPE_DIGIT }, // number, decimal digit
	{ "Nl", TYPE_ALPHA }, // number, letter
	{ "No", 0U }, // number, other
	{ "Zs", TYPE_SPACE }, // separator, space
	{ "Zl", TYPE_SPACE }, // separator, line
	{ "Zp", TYPE_SPACE }, // separator, paragraph
	{ "Cc", TYPE_CONTROL }, // other, control
	{ "Cf", TYPE_CONTROL }, // other, format
	{ "Cs", 0U }, // other, surrogate
	{ "Co", 0U }, // other, private use
	{ "Cn", 0U }, // other, not assigned

	// informative
	{ "Lm", TYPE_ALPHA }, // letter, modifier
	{ "Lo", TYPE_ALPHA }, // letter, other
	{ "Pc", TYPE_PUNCT }, // punctuation, connector
	{ "Pd", TYPE_PUNCT }, // punctuation, dash
	{ "Ps", TYPE_PUNCT }, // punctuation, ope
	{ "Pe", TYPE_PUNCT }, // punctuation, close
	{ "Pi", TYPE_PUNCT }, // punctuation, initial quote
	{ "Pf", TYPE_PUNCT }, // punctuation, final quote
	{ "Po", TYPE_PUNCT }, // punctuation, other
	{ "Sm", 0U }, // symbol, math
	{ "Sc", 0U }, // symbol, currency
	{ "Sk", 0U }, // symbol, modifier
	{ "So", 0U } // symbol, other
};

using DecompositionTag_t = std::int8_t;
enum EDecompositionTag : DecompositionTag_t
{
	DECOMPOSITION_COMBINING = -2,
	DECOMPOSITION_CANONICAL = -1,
	DECOMPOSITION_FONT = 0,
	DECOMPOSITION_NO_BREAK = 1,
	DECOMPOSITION_INITIAL = 2,
	DECOMPOSITION_MEDIAL = 3,
	DECOMPOSITION_FINAL = 4,
	DECOMPOSITION_ISOLATED = 5,
	DECOMPOSITION_CIRCLE = 6,
	DECOMPOSITION_SUPER = 7,
	DECOMPOSITION_SUB = 8,
	DECOMPOSITION_VERTICAL = 9,
	DECOMPOSITION_WIDE = 10,
	DECOMPOSITION_NARROW = 11,
	DECOMPOSITION_SMALL = 12,
	DECOMPOSITION_SQUARE = 13,
	DECOMPOSITION_FRACTION = 14,
	DECOMPOSITION_COMPAT = 15,
	DECOMPOSITION_MAX = 16
};
static constexpr std::array<std::string_view, DECOMPOSITION_MAX> arrUnicodeDecompositionTags =
{
	"<font>",
	"<noBreak>",
	"<initial>",
	"<medial>",
	"<final>",
	"<isolated>",
	"<circle>",
	"<super>",
	"<sub>",
	"<vertical>",
	"<wide>",
	"<narrow>",
	"<small>",
	"<square>",
	"<fraction>",
	"<compat>"
};

static std::map<std::uint32_t, WideCharacterTypeFlags_t> mapCategoryTable = { };

struct DecompositionEntry_t
{
	std::ptrdiff_t nTag;
	std::vector<std::uint32_t> vecCodePoints;
};
static std::map<std::uint32_t, DecompositionEntry_t> mapDecompositionTable = { };

static std::vector<std::string> SplitString(const std::string& strSource, const char chDelimiter)
{
	std::vector<std::string> vecTokens;

	std::size_t nTokenBegin = 0U;
	std::size_t nTokenEnd = strSource.find(chDelimiter);
	while (nTokenEnd != std::string::npos)
	{
		vecTokens.push_back(strSource.substr(nTokenBegin, nTokenEnd - nTokenBegin));
		nTokenBegin = nTokenEnd + 1U;
		nTokenEnd = strSource.find(chDelimiter, nTokenBegin);
	}
	// push the last token, @note: 'std::getline' will not do this if last value is empty
	vecTokens.push_back(strSource.substr(nTokenBegin, strSource.length() - nTokenBegin));

	return vecTokens;
}

// @credits: https://www.unicode.org/L2/L1999/UnicodeData.html
static bool ParseUnicodeData(const char* szFilePath)
{
	std::ifstream ifsFile(szFilePath);
	if (!ifsFile.is_open())
	{
		std::cerr << "cannot open input file \"" << szFilePath << "\"\n";
		return false;
	}

	std::uint32_t nRangeCodePoint = ~0U;

	std::string strLine;
	while (std::getline(ifsFile, strLine))
	{
		std::vector<std::string> vecTokens = SplitString(strLine, ';');
		if (vecTokens.size() < 15)
			continue;
		
		const std::uint32_t nCodePoint = std::stoul(vecTokens[0], nullptr, 16);
		const std::string& strName = vecTokens[1];
		const std::string& strCategory = vecTokens[2];
		const std::string& strCombiningClass = vecTokens[3];
		const std::string& strBidirection = vecTokens[4];
		const std::string& strDecomposition = vecTokens[5];
		const std::string& strDecimal = vecTokens[6];
		const std::string& strDigit = vecTokens[7];
		const std::string& strNumeric = vecTokens[8];
		const std::string& strMirrored = vecTokens[9];
		const std::string& strOldName = vecTokens[10];
		const std::string& strComment = vecTokens[11];
		const std::string& strUpper = vecTokens[12];
		const std::string& strLower = vecTokens[13];
		const std::string& strTitle = vecTokens[14];

		if (!mapUnicodeCategories.contains(strCategory))
		{
			std::cerr << "unknown category \"" << strCategory << "\"\n";
			return false;
		}

		mapCategoryTable[nCodePoint] = mapUnicodeCategories[strCategory];

		if (!strDecimal.empty())
			mapCategoryTable[nCodePoint] |= TYPE_DIGIT;

		// unroll the first/last pairs
		if (strName.ends_with(", First>"))
			nRangeCodePoint = nCodePoint;
		else if (strName.ends_with(", Last>"))
		{
			if (nRangeCodePoint == ~0U)
			{
				std::cerr << "invalid code point range\n";
				return false;
			}

			while (nRangeCodePoint < nCodePoint)
			{
				mapCategoryTable[nRangeCodePoint] = mapCategoryTable[nCodePoint];
				nRangeCodePoint++;
			}

			nRangeCodePoint = ~0U;
		}

		// check if decomposition is present
		if (strDecomposition.empty())
			continue;

		// @note: there's multiple decomposition variants: XXXX (canonical codepoint), XXXX XXXX (codepoint combining), <%tag%> ... (tagged codepoint list)
		std::vector<std::string> vecDecompositionTokens = SplitString(strDecomposition, ' ');
		if (vecDecompositionTokens.empty())
		{
			std::cerr << "failed to parse decomposition\n";
			continue;
		}

		// look for decomposition tag
		std::size_t nCodePointCount = vecDecompositionTokens.size();
		std::ptrdiff_t nDecompositionTag = DECOMPOSITION_CANONICAL;
		if (const auto itDecompositionTag = std::ranges::find(arrUnicodeDecompositionTags, vecDecompositionTokens[0]); itDecompositionTag != arrUnicodeDecompositionTags.end())
		{
			nDecompositionTag = std::distance(arrUnicodeDecompositionTags.begin(), itDecompositionTag);
			--nCodePointCount;
		}

		std::vector<std::uint32_t> vecCodePoints(nCodePointCount);

		const std::size_t nInitialIndex = vecDecompositionTokens.size() - nCodePointCount;
		if (nInitialIndex == 0U && nCodePointCount > 1U)
			nDecompositionTag = DECOMPOSITION_COMBINING;

		// go through each decomposition codepoint
		for (std::size_t i = nInitialIndex; i < vecDecompositionTokens.size(); ++i)
		{
			const std::uint32_t nDecompositionCodePoint = std::stoul(vecDecompositionTokens[i], nullptr, 16);
			vecCodePoints[i - nInitialIndex] = nDecompositionCodePoint;
		}

		mapDecompositionTable[nCodePoint] = { nDecompositionTag, std::move(vecCodePoints) };
	}

	// copy flags to composition characters
	for (const auto& [nCodePoint, decomposition] : mapDecompositionTable)
	{
		if (decomposition.nTag == DECOMPOSITION_CANONICAL)
			for (const std::uint32_t nDecompositionCodePoint : decomposition.vecCodePoints)
				mapCategoryTable[nCodePoint] |= mapCategoryTable[nDecompositionCodePoint];
		else if (decomposition.nTag == DECOMPOSITION_SUPER && (mapCategoryTable[decomposition.vecCodePoints[0]] & TYPE_DIGIT))
			mapCategoryTable[nCodePoint] |= TYPE_DIGIT;
	}

	// manually set flags for C-standard specific space characters 
	for (const std::uint32_t nCodePoint : { 0x0009, 0x000A, 0x000B, 0x000C, 0x000D, 0x0085 })
		mapCategoryTable[nCodePoint] |= TYPE_SPACE;

	// manually set flags for C-standard specific blank characters 
	for (const std::uint32_t nCodePoint : { 0x0009, 0x0020, 0x3000, 0xFEFF })
		mapCategoryTable[nCodePoint] |= TYPE_BLANK;

	// manually set flags for C-standard specific punctuation characters 
	for (const std::uint32_t nCodePoint : { 0x24, 0x2B, 0x3C, 0x3D, 0x3E, 0x5E, 0x60, 0x7C, 0x7E, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7 /* @note: in previous versions had "So" category, now "Po" */, 0xA8, 0xA9, 0xAA, 0xAC, 0xAD, 0xAE, 0xAF, 0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6 /* @note: in previous versions had "So" category, now "Po" */, 0xB8, 0xB9, 0xBA, 0xBC, 0xBD, 0xBE, 0xD7, 0xF7 })
		mapCategoryTable[nCodePoint] |= TYPE_PUNCT;

	// manually set flags for C-standard specific alpha characters 
	for (const std::uint32_t nCodePoint : { 0xE31, 0xE34, 0xE35, 0xE36, 0xE37, 0xE38, 0xE39, 0xE3A, 0xE47, 0xE48, 0xE49, 0xE4A, 0xE4B, 0xE4C, 0xE4D, 0xE4E, 0x1885, 0x1886 })
		mapCategoryTable[nCodePoint] |= TYPE_ALPHA;

	// manually set flags for C-standard specific lowercase characters 
	for (const std::uint32_t nCodePoint :
	{
		0xAA, // @note: in previous versions had "Ll" category, now "Lo"
		0xBA, // @note: in previous versions had "Ll" category, now "Lo"
		0x2071, // @note: in previous versions had "Ll" category, now "Lm"
		0x207F // @note: in previous versions had "Ll" category, now "Lm"
	})
	{
		mapCategoryTable[nCodePoint] &= ~TYPE_UPPER;
		mapCategoryTable[nCodePoint] |= TYPE_LOWER;
	}

#ifdef WCTYPE_MS_COMPATIBLE
	// manually set flags for C-standard specific hex digit characters 
	for (const std::uint32_t nCodePoint : { '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B', 'C', 'D', 'E', 'F', 'a', 'b', 'c', 'd', 'e', 'f' })
	{
		mapCategoryTable[nCodePoint] |= TYPE_HEX;

		// set also for other wide characters
		for (const auto& [nWideCodePoint, decomposition] : mapDecompositionTable)
		{
			if (decomposition.nTag != DECOMPOSITION_WIDE)
				continue;

			for (const std::uint32_t nDecompositionCodePoint : decomposition.vecCodePoints)
			{
				if (nDecompositionCodePoint != nCodePoint)
					continue;

				mapCategoryTable[nWideCodePoint] |= mapCategoryTable[nDecompositionCodePoint];
			}
		}
	}
#endif

#ifndef WCTYPE_NO_STRICT
	// manually undefine new codepoints that are not defined in the C-standard for whatever reason
	for (const std::uint32_t nCodePoint : { 0x02B9, 0x02BA, 0x02C6, 0x02C7, 0x02C8, 0x02C9, 0x02CA, 0x02CB, 0x02CC, 0x02CD, 0x02CE, 0x02CF, 0x02EC, 0x0374, 0x2070, 0x2074, 0x2075, 0x2076, 0x2077, 0x2078, 0x2079, 0x2E2F, 0xA67F, 0xA717, 0xA718, 0xA719, 0xA71A, 0xA71B, 0xA71C, 0xA71D, 0xA71E, 0xA71F, 0xA788 })
		mapCategoryTable[nCodePoint] = 0U;
#endif

	return true;
}

// reformat unicode data into lookup table of C-standard wide character types
static void DumpCharacterTypeTable(const char* szFilePath)
{
	constexpr const char* szDefaultFilePath = "unicode-wctype.h";
	if (szFilePath == nullptr)
		szFilePath = szDefaultFilePath;

	std::ofstream ofsFile(szFilePath);
	if (!ofsFile.is_open())
	{
		std::cerr << "cannot create output file \"" << szFilePath << "\"\n";
		return;
	}

	std::cout << "building the character type table\n";

	std::map<std::uint32_t, std::uint16_t> mapOffsetTable;
	std::vector<std::uint16_t> vecValuesTable;
	std::map<std::string, std::uint16_t> mapSequenceOffset;

	// @note: declare the sliding window length, the chosen value is the most storage efficient, as far as i've tested
	constexpr std::uint32_t nWindowLength = 32;
	static_assert((nWindowLength != 0U) && ((nWindowLength & (nWindowLength - 1U)) == 0U)); // window must be power of two

	std::uint32_t uWindowShift;
	::_BitScanReverse(reinterpret_cast<unsigned long*>(&uWindowShift), nWindowLength);

	// merge duplicate table rows
	const std::uint32_t nRowCount = (0xFFFF >> uWindowShift) + 1U;
	for (std::uint32_t uRow = 0U; uRow < nRowCount; ++uRow)
	{
		// convert bytes of the current window into string
		std::string strSequence;
		for (std::uint32_t uColumn = 0U; uColumn < nWindowLength; ++uColumn)
		{
			const WideCharacterTypeFlags_t nFlags = mapCategoryTable[(uRow << uWindowShift) + uColumn];

			if constexpr (sizeof(WideCharacterTypeFlags_t) == sizeof(std::uint8_t))
				strSequence.append({ arrAphaNumbericLUT[(nFlags >> 4U)], arrAphaNumbericLUT[(nFlags & 0xF)] });
			else
			{
				const std::uint8_t uHighByte = nFlags >> 8U;
				const std::uint8_t uLowByte = nFlags & 0xFF;
				strSequence.append({ arrAphaNumbericLUT[(uHighByte >> 4U)], arrAphaNumbericLUT[(uHighByte & 0xF)], arrAphaNumbericLUT[(uLowByte >> 4U)], arrAphaNumbericLUT[(uLowByte & 0xF)] });
			}
		}

		// check if we can reuse an existing row
		if (mapSequenceOffset.contains(strSequence))
			mapOffsetTable[uRow] = mapSequenceOffset[strSequence];
		// otherwise create a new row
		else
		{
			mapSequenceOffset[strSequence] = mapOffsetTable[uRow] = vecValuesTable.size();
			for (std::uint32_t i = 0U; i < nWindowLength; ++i)
				vecValuesTable.push_back(mapCategoryTable[(uRow << uWindowShift) + i]);
		}
	}

	// validate compressed lookup table
	for (std::uint32_t i = 0; i <= 0xFFFF; ++i)
	{
		if (mapCategoryTable[i] != vecValuesTable[mapOffsetTable[i >> uWindowShift] + (i & (nWindowLength - 1U))])
		{
			std::cerr << "data of the compressed table doesn't match\n";
			return;
		}
	}

	ofsFile << "// autogenerated with 'q-tee/tools/unicode-wctype'\n// @note: sliding window length: " << nWindowLength << ", approximate total size: ~" << ((mapOffsetTable.size() * sizeof(std::uint16_t) + vecValuesTable.size() * sizeof(WideCharacterTypeFlags_t)) >> 10U) << "KB\n\n";

	// dump table offsets
	ofsFile << "// mapping of codepoint block to lookup table block offset\nconstexpr std::uint16_t arrWideCharacterTypeOffsets[" << std::dec << mapOffsetTable.size() << "] =\n{\n\t";

	constexpr unsigned int nOffsetColumns = 8U;
	std::uint32_t nOffsetIndex = 0U;
	while (true)
	{
		ofsFile << "0x" << std::hex << std::uppercase << std::setw(4) << std::setfill('0') << mapOffsetTable[nOffsetIndex];

		if (nOffsetIndex == mapOffsetTable.size() - 1U)
			break;

		if ((nOffsetIndex + 1U) % nOffsetColumns == 0U)
			ofsFile << ",\n\t";
		else
			ofsFile << ", ";

		++nOffsetIndex;
	}
	ofsFile << "\n};\n\n";

	// dump table values
	ofsFile << "// lookup table for wide character type flags\nconstexpr "
		#ifdef WCTYPE_MS_COMPATIBLE
		"std::uint16_t"
		#else
		"std::uint8_t"
		#endif
		" arrWideCharacterTypeLUT[" << std::dec << vecValuesTable.size() << "] = \n{\n\t";

	constexpr unsigned int nValueColumns = sizeof(WideCharacterTypeFlags_t) == sizeof(std::uint8_t) ? 16U : 8U;
	std::uint32_t nValueIndex = 0U;
	while (true)
	{
		ofsFile << "0x" << std::hex << std::uppercase << std::setw(sizeof(WideCharacterTypeFlags_t) * 2U) << std::setfill('0') << vecValuesTable[nValueIndex];

		if (nValueIndex == vecValuesTable.size() - 1U)
			break;

		if ((nValueIndex + 1U) % nValueColumns == 0U)
			ofsFile << ",\n\t";
		else
			ofsFile << ", ";

		++nValueIndex;
	}
	ofsFile << "\n};\n";

	ofsFile.close();
	std::cout << "successfuly dump character type table into \"" << szFilePath << "\" file\n";
}

int main(int argc, char* argv[])
{
	if (argc <= 1)
	{
		std::cerr << "input file path is not specified\nusage: unicode-wctype.exe input_filepath.txt [output_filepath.h]";
		return 1;
	}

	if (!ParseUnicodeData(argv[1]))
	{
		std::cerr << "failed to parse unicode date from \"" << argv[1] << "\" file\n";
		return 1;
	}

	DumpCharacterTypeTable(argc > 2 ? argv[2] : nullptr);
	return 0;
}
