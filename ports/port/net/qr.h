/*
 * qr.h  A small QR code (qr.c)
 */

#ifndef QR_H
#define QR_H

#define QR_MOST 37      /* modules a side, at most */

/* text (capitals, digits, space and $%*+-./: only, up to 154 of them) into cells of QR_MOST by QR_MOST, 1 dark: its
   side, or 0 when it doesn't fit */
int qr_make(const char* text, unsigned char cells[QR_MOST][QR_MOST]);

#endif
