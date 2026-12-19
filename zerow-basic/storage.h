// storage.h - SAVE/LOAD storage for CardputerZero.
// Stage 4: slots 0..N_FLASH_STORAGE-1 live as files on the
// boot microSD (slot n -> "CPZB/CPZBnn.TXT" inside the
// dedicated folder "CPZB" on the card - named "IJB" up to
// stage 16, renamed in stage 17 - created automatically
// when missing; see kernel.cpp's SdReadSlot/SdWriteSlot).
// Contents survive power-off. This replaces the stage 1-3
// RAM-backed store (whose contents were lost on power off).
//
// File format (stage 4 v3): plain text - the same lines
// LIST shows, "<line number> <source>" with CRLF endings -
// so a file can be viewed and edited in a text editor on a
// PC. This works because the core stores program lines as
// source text (its list image is [int16 number][uint8
// length][source text] records); IJB_save() converts the
// list image to text and IJB_load() parses text back into
// a list image:
//   - a line must start with a line number (1..32767);
//     other lines are ignored
//   - lines take effect in file order, each replacing a
//     line with the same number, exactly as if typed; a
//     number with no source text deletes that line
//   - the image is rebuilt in ascending line-number order,
//     which the core's LOAD scan requires
//   - LF and CRLF endings are both accepted, with or
//     without a final newline
//   - loading replaces the current program (the core
//     clears the list before calling IJB_load)
// Files left by earlier builds (IJBnn.BIN in the folder or
// in the root, and the IJB/IJBnn.TXT layout used up to
// stage 16) are not read. EEPROM slots (100+) are not
// supported and report an error, as before.
//
// FILES compatibility: the core's FILES command peeks at
// the first 32 bytes of the binary list image and checks
// the return value against 32, so IJB_load() always builds
// the full image in a scratch buffer and copies out the
// requested prefix, returning sizelimit on success - the
// same outward semantics the binary format had.
#ifndef __STORAGE_H__
#define __STORAGE_H__

// Upper bound for one slot's text. An 8192-byte program
// needs at most ~19 KB of text (each stored line adds its
// number, a space and a CRLF on top of its body bytes).
// A file that does not fit is reported as a file error.
#define IJB_TEXT_MAX 24576

static uint8 ijb_textbuf[IJB_TEXT_MAX];
static uint16 ijb_imgbuf[IJB_SIZEOF_LIST / 2];

static void flash_init() {
	// Mount the microSD now (idempotent). Failure is not
	// fatal: SAVE/LOAD retry the mount on every access and
	// simply report a file error while the card is unusable.
	plat_sd_prepare();
}

S_INLINE int IJB_file() {
	return _g.lastfile;
}

static int ijb_txt_len(const char* s) {
	int n = 0;
	while (s[n])
		n++;
	return n;
}

// Convert a list image (records starting at list, size =
// program size without the terminating int16 0) to text.
// Returns the text length, or -1 if it exceeds outmax.
static int ijb_image_to_text(const uint8* list, int size,
			     uint8* out, int outmax) {
	int pos = 0;
	int index = 0;
	while (index < size) {
		int num = *(const int16*)(list + index);
		if (num == 0)
			break;
		const char* body = (const char*)(list + index + 3);
		int bodylen = ijb_txt_len(body);
		// line number, decimal (stored numbers are > 0)
		char rev[6];
		int nr = 0;
		int v = num;
		if (v == 0)
			rev[nr++] = '0';
		while (v > 0) {
			rev[nr++] = (char)('0' + v % 10);
			v /= 10;
		}
		if (pos + nr + 1 + bodylen + 2 > outmax)
			return -1;
		while (nr > 0)
			out[pos++] = (uint8)rev[--nr];
		out[pos++] = ' ';
		for (int i = 0; i < bodylen; i++)
			out[pos++] = (uint8)body[i];
		out[pos++] = '\r';
		out[pos++] = '\n';
		index += list[index + 2] + 4;
	}
	return pos;
}

// Parse text and rebuild a list image in ijb_imgbuf.
// Returns the image size (program size + 2 for the
// terminating int16 0). Lines are applied in file order
// with the same replace/delete semantics as typed input
// (see command_edit in the core); the stored body of one
// line is capped at 254 bytes, the list format's limit.
static int ijb_text_to_image(const uint8* text, int textlen) {
	uint8* img = (uint8*)ijb_imgbuf;
	int imgsize = 0;	// record bytes, without terminator
	int pos = 0;
	while (pos < textlen) {
		int eol = pos;
		while (eol < textlen && text[eol] != '\n')
			eol++;
		int lend = eol;
		if (lend > pos && text[lend - 1] == '\r')
			lend--;

		int q = pos;
		while (q < lend && (text[q] == ' ' || text[q] == '\t'))
			q++;
		int num = 0;
		int ndig = 0;
		while (q < lend && text[q] >= '0' && text[q] <= '9') {
			if (num < 100000)
				num = num * 10 + (text[q] - '0');
			q++;
			ndig++;
		}
		if (ndig >= 1 && ndig <= 5 && num >= 1 && num <= 32767) {
			while (q < lend && (text[q] == ' ' || text[q] == '\t'))
				q++;
			int bodylen = lend - q;

			// insertion point: first record with a
			// number >= num; an equal one is replaced
			int ins = imgsize;
			int foundrec = 0;
			for (int idx = 0; idx < imgsize; ) {
				int n2 = *(int16*)(img + idx);
				int rec = img[idx + 2] + 4;
				if (n2 >= num) {
					ins = idx;
					if (n2 == num)
						foundrec = rec;
					break;
				}
				idx += rec;
			}

			int stored = 0;
			int rec = 0;
			if (bodylen > 0) {
				if (bodylen > 254)
					bodylen = 254;
				stored = bodylen + (bodylen & 1);
				rec = stored + 4;
			}
			if (bodylen == 0 || imgsize - foundrec + rec
					<= IJB_SIZEOF_LIST - 2) {
				if (foundrec > 0) {
					for (int i = ins + foundrec; i < imgsize; i++)
						img[i - foundrec] = img[i];
					imgsize -= foundrec;
				}
				if (bodylen > 0) {
					for (int i = imgsize - 1; i >= ins; i--)
						img[i + rec] = img[i];
					*(int16*)(img + ins) = (int16)num;
					img[ins + 2] = (uint8)stored;
					for (int i = 0; i < bodylen; i++)
						img[ins + 3 + i] = text[q + i];
					img[ins + 3 + bodylen] = 0;
					if (bodylen & 1)
						img[ins + 3 + bodylen + 1] = 0;
					imgsize += rec;
				}
			}
			// a line that no longer fits is skipped,
			// like OUT OF MEMORY on typed input
		}
		// lines without a valid line number are ignored
		pos = (eol < textlen) ? eol + 1 : textlen;
	}
	*(int16*)(img + imgsize) = 0;
	return imgsize + 2;
}

// err:1 no_err:0
static int IJB_save(int n, uint8* list, int size) {
	_g.lastfile = n;
	if (0 <= n && n < N_FLASH_STORAGE) {
		int textlen = ijb_image_to_text(list, size,
						ijb_textbuf, IJB_TEXT_MAX);
		if (textlen < 0)
			return 1;
		return plat_sd_save(n, ijb_textbuf, textlen);
	}
	return 1;
}

// ret:size if:-1 err
static int IJB_load(int n, uint8* list, int sizelimit, int init) {
	if (init) {
		_g.lastfile = n;
	}
	if (0 <= n && n < N_FLASH_STORAGE) {
		int read = plat_sd_load(n, ijb_textbuf, IJB_TEXT_MAX);
		if (read < 0 || read >= IJB_TEXT_MAX) {
			// no file for this slot (or far too large
			// to be a program text)
			*(uint16*)list = 0;
			return -1;
		}
		int imgsize = ijb_text_to_image(ijb_textbuf, read);
		uint8* img = (uint8*)ijb_imgbuf;
		int ncopy = imgsize < sizelimit ? imgsize : sizelimit;
		for (int i = 0; i < ncopy; i++)
			list[i] = img[i];
		for (int i = ncopy; i < sizelimit; i++)
			list[i] = 0;
		return sizelimit;
	}
	return -1;
}

#endif
