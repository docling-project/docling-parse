//-*-C++-*-

#ifndef PDF_UTILS_STRING_H
#define PDF_UTILS_STRING_H

namespace utils
{
  namespace string
  {
    bool is_valid_utf8(const std::string& val)
    {
      return utf8::is_valid(val.begin(), val.end());
    }

    std::string fix_into_valid_utf8(const std::string& val)
    {
      std::string res;
      if (!is_valid_utf8(val))
	{
	  utf8::replace_invalid(val.begin(), val.end(), std::back_inserter(res));
	}
      else
	{
	  res = val; // Copy the original string if it's already valid
	}
      
    return res;
    }

    int count_unicode_characters(const std::string& utf8_string)
    {
      int count = 0;

      std::size_t i = 0;
      while (i < utf8_string.size())
	{
	  unsigned char c = static_cast<unsigned char>(utf8_string[i]);

	  // Check the number of leading 1 bits in the byte
	  if ((c & 0x80) == 0) { 
	    // 1-byte character (ASCII)
            i += 1;
	  } else if ((c & 0xE0) == 0xC0) { 
            // 2-byte character
            i += 2;
	  } else if ((c & 0xF0) == 0xE0) { 
            // 3-byte character
            i += 3;
	  } else if ((c & 0xF8) == 0xF0) { 
            // 4-byte character
            i += 4;
	  } else {
            // Invalid UTF-8 byte
	    return -1;
	  }
	  
	  ++count; // Increment character count
	}

      return count;
    }
    
    std::vector<std::string> split_unicode_characters(const std::string& utf8_string)
    {
      std::vector<std::string> chars;

      std::size_t i = 0;
      while (i < utf8_string.size())
	{
	  unsigned char c = static_cast<unsigned char>(utf8_string[i]);

	  std::size_t len = 1;
	  if      ((c & 0x80) == 0x00) { len = 1; }
	  else if ((c & 0xE0) == 0xC0) { len = 2; }
	  else if ((c & 0xF0) == 0xE0) { len = 3; }
	  else if ((c & 0xF8) == 0xF0) { len = 4; }
	  else
	    {
	      // Invalid UTF-8 lead byte: keep it as a single-byte character
	      len = 1;
	    }

	  if (i + len > utf8_string.size())
	    {
	      len = utf8_string.size() - i;
	    }

	  chars.push_back(utf8_string.substr(i, len));
	  i += len;
	}

      return chars;
    }

    bool is_integer(const std::string & s)
    {
      return std::regex_match(s, std::regex("(-)?[0-9]+"));
    }

    bool is_number(const std::string & s)
    {
      return std::regex_match(s, std::regex("(-)?[0-9]+(\\.[0-9]+)?"));
    }

    std::string to_lower(std::string text)
    {
      // Convert the string to lowercase
      std::transform(text.begin(), text.end(), text.begin(),
		     [](unsigned char c) { return std::tolower(c); });

      return text;
    }
    
    std::string strip(std::string& line)
    {
      std::string result = line;

      while(line.size()>0 and line.back()==' ')
        line.pop_back();

      while(line.size()>0 and line.front()==' ')
        line.erase(line.begin());

      return result;
    }

    std::vector<std::string> split(std::string line,
                                   std::string delim)
    {
      std::vector<std::string> elems;

      size_t pos = 0;
      std::string token;

      while((pos = line.find(delim)) != std::string::npos)
        {
          token = line.substr(0, pos);
          elems.push_back(token);

          //std::cout << token << std::endl;
          line.erase(0, pos + delim.length());
        }

      //std::cout << s << std::endl;
      elems.push_back(line);

      return elems;
    }

    uint32_t hex_to_numb(std::string hex)
    {
      return std::stoul(hex, NULL, 16);
    }

    std::vector<uint32_t> hex_to_vec(std::string hex_str, int num_char)
    {
      assert(hex_str.size()%num_char==0);

      std::vector<uint32_t> vec;
      for(int l=0; l<hex_str.size(); l+=num_char)
        {
          std::string hex = hex_str.substr(l, num_char);
          uint32_t    ind = hex_to_numb(hex);//std::stoul(hex, NULL, 16);

          vec.push_back(ind);
        }

      return vec;
    }

    std::string vec_to_utf8(std::vector<uint32_t>& vec)
    {
      size_t      len = 64+8*vec.size();
      std::string str(len, ' ');

      auto itr = utf8::utf16to8(vec.begin(), vec.end(), str.begin());
      str.erase(itr, str.end());

      return str;
    }

    std::string vec_to_utf8(std::vector<std::string>& vec)
    {
      std::vector<uint32_t> vec_={};

      for(auto item:vec)
	{
	  vec_.push_back(hex_to_numb(item));
	}

      return vec_to_utf8(vec_);
    }

    std::string hex_to_utf8(std::string hex_str, int num_char)
    {
      /*
        assert(hex_str.size()%4==0);

        std::vector<uint32_t> vec;
        for(int l=0; l<hex_str.size(); l+=4)
        {
        std::string hex = hex_str.substr(l, 4);
        uint32_t    ind = std::stoul(hex, NULL, 16);

        vec.push_back(ind);
        }
      */
      std::vector<uint32_t> vec = hex_to_vec(hex_str, num_char);

      return vec_to_utf8(vec);
    }

    std::string replace(std::string& text, const std::string& word_0, const std::string& word_1)
    {
      if(word_0==word_1)
	{
	  return text;
	}

      std::size_t pos=0;
      while(pos<text.size())
	{			          
	  pos = text.find(word_0, pos);
	  if(pos==std::string::npos)
	    {
	      break;
	    }

	  text.replace(pos, word_0.size(), word_1);
	  pos += word_1.size();
	}
      
      return text;
    }

    bool is_space(char32_t c)
    {
      static const std::unordered_set<char32_t> unicode_spaces = {
        0x0009, 0x000A, 0x000B, 0x000C, 0x000D, 0x0020, 0x0085, 0x00A0,
        0x1680, 0x2000, 0x2001, 0x2002, 0x2003, 0x2004, 0x2005, 0x2006,
        0x2007, 0x2008, 0x2009, 0x200A, 0x2028, 0x2029, 0x202F, 0x205F, 0x3000
      };
      return unicode_spaces.count(c) > 0;
    }
    
    bool is_space(const std::string& val)
    {
      if(val.size()==0)
	{
	  return false;
	}
      
      if(utf8::is_valid(val.begin(), val.end()))
	{
	  std::vector<uint32_t> utf32_chars={};
	  utf8::utf8to32(val.begin(), val.end(), std::back_inserter(utf32_chars));
	  
	  if(utf32_chars.size()==1)
	    {
	      return is_space(utf32_chars.at(0));
	    }
	  else
	    {
	      return false;
	    }
	}
      
      return false;      
    }
    
    bool is_control(const std::string& val)
    {
      if(val.size()==0 or not utf8::is_valid(val.begin(), val.end()))
	{
	  return false;
	}

      std::vector<uint32_t> utf32_chars={};
      utf8::utf8to32(val.begin(), val.end(), std::back_inserter(utf32_chars));

      // C0 controls, DEL and C1 controls
      return utf32_chars.size()==1 and
	(utf32_chars.at(0)<0x0020 or
	 (0x007F<=utf32_chars.at(0) and utf32_chars.at(0)<=0x009F));
    }

    // Function to check if a Unicode character is punctuation or whitespace
    bool is_punctuation_or_space(char32_t ch)
    {
      static const std::unordered_set<char32_t> punctuationAndSpaces = {
        U' ', U'\t', U'\n', U'\r', U'\f', U'\v',  // Whitespace characters
        U'.', U',', U';', U':', U'!', U'?',       // Basic punctuation
        U'(', U')', U'[', U']', U'{', U'}',       // Brackets
        U'\'', U'\"', U'`', U'‘', U'’', U'“', U'”', // Quotes
        U'-', U'–', U'—', U'_',                  // Hyphens and dashes
        U'/', U'\\', U'|', U'@', U'#', U'%', U'&', U'*', U'+', U'=', U'<', U'>'
      };
      
      // Check if character is in the punctuation set
      if(punctuationAndSpaces.count(ch))
	{
	  return true;
	}
      
      // Additional Unicode punctuation ranges
      return (ch >= 0x2000 && ch <= 0x206F) ||  // General Punctuation block
	(ch >= 0x3000 && ch <= 0x303F) ||  // CJK Symbols and Punctuation
	(ch >= 0xFE50 && ch <= 0xFE6F) ||  // Small Form Variants
	(ch >= 0xFF00 && ch <= 0xFF0F) ||  // Fullwidth punctuation
	(ch >= 0xFF1A && ch <= 0xFF1F) ||  // More fullwidth punctuation
	(ch >= 0xFF3B && ch <= 0xFF5E);    // Fullwidth brackets and symbols
    }

    bool is_punctuation_or_space(const std::string& val)
    {
      if(val.size()==0)
	{
	  return false;
	}
      
      if(utf8::is_valid(val.begin(), val.end()))
	{
	  std::vector<uint32_t> utf32_chars={};
	  utf8::utf8to32(val.begin(), val.end(), std::back_inserter(utf32_chars));
	  
	  if(utf32_chars.size()==1)
	    {
	      return is_punctuation_or_space(utf32_chars.at(0));
	    }
	  else
	    {
	      return false;
	    }
	}
      
      return false;
    }
    
    // Function to check if a Unicode character belongs to an RTL script
    bool is_rtl_char(uint32_t ch)
    {
      return 
        // Arabic script
        (ch >= 0x0600 && ch <= 0x06FF) ||  // Arabic
        (ch >= 0x0750 && ch <= 0x077F) ||  // Arabic Supplement
        (ch >= 0x08A0 && ch <= 0x08FF) ||  // Arabic Extended-A
        (ch >= 0xFB50 && ch <= 0xFDFF) ||  // Arabic Presentation Forms-A
        (ch >= 0xFE70 && ch <= 0xFEFF) ||  // Arabic Presentation Forms-B

        // Hebrew script
        (ch >= 0x0590 && ch <= 0x05FF) ||  // Hebrew
        (ch >= 0xFB1D && ch <= 0xFB4F) ||  // Hebrew Presentation Forms

        // Syriac script
        (ch >= 0x0700 && ch <= 0x074F) ||  // Syriac

        // Thaana script
        (ch >= 0x0780 && ch <= 0x07BF) ||  // Thaana

        // N'Ko script
        (ch >= 0x07C0 && ch <= 0x07FF);    // N’Ko
    }
    
    // European, Arabic-Indic and extended Arabic-Indic (Persian, Urdu)
    // digits. A run of them is written left to right even inside
    // right-to-left text.
    bool is_digit_char(uint32_t ch)
    {
      return
        (ch >= 0x0030 && ch <= 0x0039) ||  // 0-9
        (ch >= 0x0660 && ch <= 0x0669) ||  // Arabic-Indic digits
        (ch >= 0x06F0 && ch <= 0x06F9);    // extended Arabic-Indic digits
    }

    // A combining mark (general category Mn) of the scripts the parser
    // reads: Latin accents in decomposed form, Hebrew points and cantillation,
    // Arabic harakat, shadda, tanwin and Quranic marks. It belongs to the
    // letter before it in logical order (Unicode 15, 3.6, D52).
    bool is_combining_mark_char(uint32_t ch)
    {
      return
        (ch >= 0x0300 && ch <= 0x036F) ||  // combining diacritical marks
        (ch >= 0x0591 && ch <= 0x05BD) ||  // Hebrew cantillation and points
        ch == 0x05BF || ch == 0x05C1 || ch == 0x05C2 ||
        ch == 0x05C4 || ch == 0x05C5 || ch == 0x05C7 ||
        (ch >= 0x0610 && ch <= 0x061A) ||  // Arabic honorifics
        (ch >= 0x064B && ch <= 0x065F) ||  // Arabic harakat, tanwin, shadda
        ch == 0x0670 ||                    // superscript alef
        (ch >= 0x06D6 && ch <= 0x06DC) ||  // Quranic annotation marks
        (ch >= 0x06DF && ch <= 0x06E4) ||
        ch == 0x06E7 || ch == 0x06E8 ||
        (ch >= 0x06EA && ch <= 0x06ED) ||
        (ch >= 0x08D3 && ch <= 0x08FF && ch != 0x08E2) ||  // Arabic Extended-A marks
        (ch >= 0x1AB0 && ch <= 0x1AFF) ||  // combining diacritical marks extended
        (ch >= 0x1DC0 && ch <= 0x1DFF) ||  // combining diacritical marks supplement
        (ch >= 0x20D0 && ch <= 0x20FF) ||  // combining marks for symbols
        ch == 0xFB1E ||                    // Hebrew point judeo-spanish varika
        (ch >= 0xFE20 && ch <= 0xFE2F);    // combining half marks
    }

    // A letter of a right-to-left script: Arabic, Hebrew, Syriac, Thaana or
    // N'Ko, without the digits, punctuation and combining marks of those
    // blocks (bidi classes R and AL).
    bool is_right_to_left_letter_char(uint32_t ch)
    {
      return is_rtl_char(ch) &&
        !is_digit_char(ch) &&
        !is_combining_mark_char(ch) &&
        !is_punctuation_or_space(static_cast<char32_t>(ch)) &&
        !(ch == 0x060C || ch == 0x061B || ch == 0x061F ||  // Arabic comma, semicolon, question mark
          ch == 0x066A || ch == 0x066B || ch == 0x066C ||  // Arabic percent, decimal and thousands separators
          ch == 0x06D4);                                   // Arabic full stop
    }

    // Separators that stay inside a number when they stand between two
    // digits, such as 9٬039٬000, 3.5, 1401/05/12 or 12:30.
    bool is_number_separator_char(uint32_t ch)
    {
      return
        ch == 0x002C || ch == 0x002E || ch == 0x002F || ch == 0x003A ||
        ch == 0x066B ||  // Arabic decimal separator
        ch == 0x066C;    // Arabic thousands separator
    }

    // Characters of bidi class ET (European number terminator, UAX #9,
    // Table 4) that are common in text: percent and per-mille signs,
    // currency signs, degree and plus-minus. Rule W5 makes a sequence of
    // them next to a number part of that number.
    bool is_number_terminator_char(uint32_t ch)
    {
      return
        ch == 0x0023 || ch == 0x0024 || ch == 0x0025 ||  // # $ %
        (ch >= 0x00A2 && ch <= 0x00A5) ||  // cent, pound, currency, yen
        ch == 0x00B0 || ch == 0x00B1 ||    // degree, plus-minus
        ch == 0x066A ||                    // Arabic percent sign
        ch == 0x2030 || ch == 0x2031 ||    // per mille, per ten thousand
        (ch >= 0x2032 && ch <= 0x2034) ||  // primes
        (ch >= 0x20A0 && ch <= 0x20CF);    // currency symbols
    }

    // Punctuation that has no strong direction of its own: bidi classes ON,
    // CS and ES (UAX #9, Table 4) without the terminators above. Inside
    // right-to-left text such a character takes its direction from its
    // neighbours (rules N1 and N2), not from an adjacent number.
    bool is_bidi_neutral_punctuation_char(uint32_t ch)
    {
      if(is_number_terminator_char(ch))
        {
          return false;
        }
      return
        (ch >= 0x0021 && ch <= 0x002F) ||  // ! " & ' ( ) * + , - . /
        (ch >= 0x003A && ch <= 0x0040) ||  // : ; < = > ? @
        (ch >= 0x005B && ch <= 0x0060) ||  // [ \ ] ^ _ `
        (ch >= 0x007B && ch <= 0x007E) ||  // { | } ~
        ch == 0x00AB || ch == 0x00BB ||    // guillemets
        ch == 0x00B7 ||                    // middle dot
        ch == 0x060C ||                    // Arabic comma (CS)
        (ch >= 0x2010 && ch <= 0x2027) ||  // dashes, quotes, bullets, ellipsis
        ch == 0x2039 || ch == 0x203A;      // single guillemets
    }

    // Paired brackets with the Bidi_Mirrored property (UAX #9, BidiBrackets
    // and BidiMirroring): +1 for an opening one, -1 for a closing one, 0
    // for any other character.
    int bracket_direction(uint32_t ch)
    {
      switch(ch)
        {
        case 0x0028: case 0x005B: case 0x007B: case 0x003C:
        case 0x00AB: case 0x2039:
          return +1;  // ( [ { < « ‹
        case 0x0029: case 0x005D: case 0x007D: case 0x003E:
        case 0x00BB: case 0x203A:
          return -1;  // ) ] } > » ›
        default:
          return 0;
        }
    }

    // The mirrored counterpart of a paired bracket, the character itself
    // for anything else.
    uint32_t mirror_bracket(uint32_t ch)
    {
      switch(ch)
        {
        case 0x0028: return 0x0029;
        case 0x0029: return 0x0028;
        case 0x005B: return 0x005D;
        case 0x005D: return 0x005B;
        case 0x007B: return 0x007D;
        case 0x007D: return 0x007B;
        case 0x003C: return 0x003E;
        case 0x003E: return 0x003C;
        case 0x00AB: return 0x00BB;
        case 0x00BB: return 0x00AB;
        case 0x2039: return 0x203A;
        case 0x203A: return 0x2039;
        default:     return ch;
        }
    }

    // A letter of a left-to-right script (bidi class L): Latin, Greek,
    // Cyrillic, Indic, CJK and so on. Digits, terminators, punctuation,
    // spaces, combining marks and right-to-left letters are not.
    bool is_strong_left_to_right_char(uint32_t ch)
    {
      if(ch < 0x0080)
        {
          return (ch >= 0x0041 && ch <= 0x005A) || (ch >= 0x0061 && ch <= 0x007A);
        }
      if(ch < 0x00C0 ||                    // Latin-1 punctuation and signs
         (ch >= 0x0300 && ch <= 0x036F) || // combining diacritical marks
         is_digit_char(ch) ||
         is_number_terminator_char(ch) ||
         is_bidi_neutral_punctuation_char(ch) ||
         is_rtl_char(ch) ||
         is_punctuation_or_space(static_cast<char32_t>(ch)))
        {
          return false;
        }
      return ch != 0x00D7 && ch != 0x00F7;  // multiplication and division signs
    }

    // Function to check if a Unicode character is a CJK character: Han,
    // Hiragana, Katakana, Hangul, Bopomofo, the CJK symbol and punctuation
    // block, and the halfwidth/fullwidth forms. Justified CJK text spreads
    // every character by the same amount, so word contraction treats the
    // gaps of such a line differently from Latin letter gaps.
    bool is_cjk_char(uint32_t ch)
    {
      return
        (ch >= 0x2E80 && ch <= 0x9FFF) ||    // CJK radicals .. unified ideographs,
                                             // including kana, Hangul jamo, bopomofo
        (ch >= 0xAC00 && ch <= 0xD7AF) ||    // Hangul syllables
        (ch >= 0xF900 && ch <= 0xFAFF) ||    // CJK compatibility ideographs
        (ch >= 0xFF00 && ch <= 0xFFEF) ||    // halfwidth and fullwidth forms
        (ch >= 0x20000 && ch <= 0x2FFFF);    // CJK unified ideographs ext. B-F
    }

    bool is_right_to_left(const std::string& val)
    {
      if(val.size()==0)
	{
	  return false;
	}
      
      if(utf8::is_valid(val.begin(), val.end()))
	{
	  std::vector<uint32_t> utf32_chars = {};
	  utf8::utf8to32(val.begin(), val.end(), std::back_inserter(utf32_chars));

	  bool result = true;
	  for(auto _:utf32_chars)
	    {
	      result = (result and is_rtl_char(_));
	    }

	  return result;
	}
      
      return false;
    }

    bool is_ligature(const std::string& val)
    {
      // Unicode Alphabetic Presentation Forms ligatures (U+FB00-U+FB06)
      static const std::unordered_set<uint32_t> unicode_ligatures = {
	0xFB00, // ﬀ Latin small ligature ff
	0xFB01, // ﬁ Latin small ligature fi
	0xFB02, // ﬂ Latin small ligature fl
	0xFB03, // ﬃ Latin small ligature ffi
	0xFB04, // ﬄ Latin small ligature ffl
	0xFB05, // ﬅ Latin small ligature long s t
	0xFB06, // ﬆ Latin small ligature st
      };

      // Common ligature strings in decomposed (ASCII) form, as PDFs often
      // map ligature glyphs to their component characters.
      // Note: "st" is commented out — it is far too common in normal text
      // to use as a reliable ligature indicator at the string level.
      // The Unicode codepoints U+FB05/U+FB06 still cover it when present.
      static const std::unordered_set<std::string> string_ligatures = {
	"ff", "fi", "fl", "ffi", "ffl",
	//"st",
      };

      if(val.size() == 0)
	{
	  return false;
	}

      if(string_ligatures.count(val))
	{
	  return true;
	}

      if(utf8::is_valid(val.begin(), val.end()))
	{
	  std::vector<uint32_t> utf32_chars = {};
	  utf8::utf8to32(val.begin(), val.end(), std::back_inserter(utf32_chars));

	  for(auto ch : utf32_chars)
	    {
	      if(unicode_ligatures.count(ch))
		{
		  return true;
		}
	    }
	}

      return false;
    }
    
  }

}

#endif
