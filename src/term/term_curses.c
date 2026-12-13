/* term_curses.c - Terminal screen update code; based on term_x11.c

   Copyright (c) 1997-2003, Sidik Isani (xhomer@isani.org)

   This file is part of Xhomer.

   Xhomer is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License version 2
   as published by the Free Software Foundation.

   Xhomer is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with Xhomer; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *
 * TODO:
 *   - Simh terminal settings are still trapping ^E.
 *   - Suspend curses control if at the simh> prompt (see man
 *     page for an example of how to do this.)
 *   - Check all keyboard mappings.
 *   - Assign alternate to CONTROL-F1 since not all text
 *     terminals may have such a key combination (linux console is
 *     one, for example, which cannot distinguish control-f1 and f1.)
 *   - Suppress error messages from xhomer itself which
 *     can corrupt the curses window.
 *   - Implement Control-L to force a refresh in case screen
 *     gets messed up anyway.
 *   - Warn if terminal window is smaller than 80x24.
 *   - Implement overlay so that underlying characters show even
 *     if the menu is up (right now, entire screen is replaced.)
 *   - Colors?
 *   - Search up/down by scanlines so that Synergy works.
 *   - ifdef-out some of the special KEY_ definitions which might
 *     be ncurses-specific (i.e., use them only if defined, otherwise
 *     this may fail to compile with older curses libraries.)
 */

#ifdef PRO

#ifdef HAS_CURSES

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <curses.h>

#include "../pro_defs.h"
#include "../pro_lk201.h"

#include "term_gfx.h"


#define PRO_FONT_SCANLINES 10

/*
 * Special key codes not defined by curses.
 */
#define ESCAPE (27)
#define CNTR(c) (1-'A'+c)
#define CNTR_F1 03776 /* Any unused keycode will do. */


LOCAL int		pro_screen_blank = 0;	/* indicates whether screen is blanked */

LOCAL WINDOW*           main_window = 0;
LOCAL WINDOW*           overlay_window = 0;

LOCAL int               titlebar_ok = 0;

/* Temporary hack for terminal types which have no "control-F1" (linux) */

LOCAL int               f1_equals_control_f1 = 0;

/* Put a title on the display window */

void pro_curses_screen_title (char *title)
{
   if (titlebar_ok)
      fprintf(stderr, "\033]2;%s\a", title);
}

LOCAL void update ()
{
   wnoutrefresh(main_window);
   if (overlay_window)
   {
      touchwin(overlay_window);
      wnoutrefresh(overlay_window);
   }
   doupdate();
}

LOCAL void pro_curses_screen_clear ()
{
   wclear(main_window);
   update();
}

/* External keyboard polling routine */

LOCAL int keyboard_get ()
{
   static int shift = 0;
   static int ctrl = 0;
   static int ch = ERR;
   int shift_wanted;
   int ctrl_wanted;
   int c;

   while (ch==ERR)
   {
      static int escape = 0; /* >0 if reading an escape sequence */
      static char escape_seq[1024];

      wnoutrefresh(main_window);
      ch = wgetch(main_window);
      if (f1_equals_control_f1 && ch == KEY_F(1))
	 ch = CNTR_F1;
      if (escape)
      {
	 escape_seq[escape-1] = ch;
	 if (!(('0'<=ch && ch<=';') ||
               ch=='(' || ch=='[' || ch=='O' || ch==ESCAPE))
	    /* filter out escape sequences not handled by curses */
	 {
	    if (ch == ERR) escape--;
            escape_seq[escape]='\0';
            escape=0;
	    if (!strcmp(escape_seq, ""))
	       ch = ESCAPE;
	    else if (!strcmp(escape_seq, "[11^")) /* rxvt */
	       ch = CNTR_F1;
	    else if (!strcmp(escape_seq, "O5P")) /* xterm */
	       ch = CNTR_F1;
	    else if (!strcmp(escape_seq, "[[A")) /* linux, F1 */
	       ch = CNTR_F1;
            else if (!strcmp(escape_seq, "[5~"))
               ch = KEY_PPAGE;
            else if (!strcmp(escape_seq, "[6~"))
               ch = KEY_NPAGE;
            else if (!strcmp(escape_seq, "[3~"))
               ch = KEY_DC;
            else if (!strcmp(escape_seq, "Ot"))
               ch = KEY_LEFT;
            else if (!strcmp(escape_seq, "Ov"))
               ch = KEY_RIGHT;
            else if (!strcmp(escape_seq, "Ox"))
               ch = KEY_UP;
            else if (!strcmp(escape_seq, "Or"))
               ch = KEY_DOWN;
            else
            {
               beep();
	       /* DEBUG:
               fprintf(stderr, "Unrecognized escape sequence: `%.900s'", escape_seq);
	       */
               ch = ERR;
            }
	 }
         else
         {
            if (escape<1022) escape++;
         }
      }
      else if (ch == ESCAPE) escape = 1;

      if (ch == ERR) return PRO_NOCHAR;
      if (escape) { ch = ERR; continue; }
   }

   /*
    * Check proper state of the control key
    */
   if (ch < ' ' || ch == CNTR_F1)
      ctrl_wanted = 1; else ctrl_wanted = 0;

   if (ctrl_wanted && !ctrl)
   {
      ctrl = 1;
      return PRO_LK201_CTRL;
   }

   /*
    * Check proper state of the shift key
    */
   if (strchr("~!@#$%^&*()_+ABCDEFGHIJKLMNOPQRSTUVWXYZ{}|:\"<>?", ch))
      shift_wanted = 1; else shift_wanted = 0;

   if (shift_wanted && !shift)
   {
      shift = 1;
      return PRO_LK201_SHIFT;
   }

   if (shift != shift_wanted || ctrl != ctrl_wanted)
   {
      ctrl = 0; shift = 0;
      return PRO_LK201_ALLUPS;
   }

   c = ch;
   ch = ERR;
   
   /* DEBUG:
   fprintf(stderr, "\r\nctrl=%d shift=%d key=%d\r\n", ctrl, shift, c);
   */

   switch (c)
   {
      case CNTR('I'): case KEY_BTAB:	  return PRO_LK201_TAB;
      case CNTR('M'):			  return PRO_LK201_RETURN;
      case ' ':				  return PRO_LK201_SPACE;
      case 'a': case 'A': case CNTR('A'): return PRO_LK201_A;
      case 'b': case 'B': case CNTR('B'): return PRO_LK201_B;
      case 'c': case 'C': case CNTR('C'): return PRO_LK201_C;
      case 'd': case 'D': case CNTR('D'): return PRO_LK201_D;
      case 'e': case 'E': case CNTR('E'): return PRO_LK201_E;
      case 'f': case 'F': case CNTR('F'): return PRO_LK201_F;
      case 'g': case 'G': case CNTR('G'): return PRO_LK201_G;
      case 'h': case 'H': case CNTR('H'): return PRO_LK201_H;
      case 'i': case 'I': /* CNTR('I') */ return PRO_LK201_I;
      case 'j': case 'J': case CNTR('J'): return PRO_LK201_J;
      case 'k': case 'K': case CNTR('K'): return PRO_LK201_K;
      case 'l': case 'L': case CNTR('L'): return PRO_LK201_L;
      case 'm': case 'M': /* CNTR('M') */ return PRO_LK201_M;
      case 'n': case 'N': case CNTR('N'): return PRO_LK201_N;
      case 'o': case 'O': case CNTR('O'): return PRO_LK201_O;
      case 'p': case 'P': case CNTR('P'): return PRO_LK201_P;
      case 'q': case 'Q': case CNTR('Q'): return PRO_LK201_Q;
      case 'r': case 'R': case CNTR('R'): return PRO_LK201_R;
      case 's': case 'S': case CNTR('S'): return PRO_LK201_S;
      case 't': case 'T': case CNTR('T'): return PRO_LK201_T;
      case 'u': case 'U': case CNTR('U'): return PRO_LK201_U;
      case 'v': case 'V': case CNTR('V'): return PRO_LK201_V;
      case 'w': case 'W': case CNTR('W'): return PRO_LK201_W;
      case 'x': case 'X': case CNTR('X'): return PRO_LK201_X;
      case 'y': case 'Y': case CNTR('Y'): return PRO_LK201_Y;
      case 'z': case 'Z': case CNTR('Z'): return PRO_LK201_Z;
      case '`': case '~':                 return PRO_LK201_TICK;
      case '1': case '!':                 return PRO_LK201_1;
      case '2': case '@':                 return PRO_LK201_2;
      case '3': case '#':                 return PRO_LK201_3;
      case '4': case '$':                 return PRO_LK201_4;
      case '5': case '%':                 return PRO_LK201_5;
      case '6': case '^': case CNTR('^'): return PRO_LK201_6;
      case '7': case '&':                 return PRO_LK201_7;
      case '8': case '*':                 return PRO_LK201_8;
      case '9': case '(':                 return PRO_LK201_9;
      case '0': case ')':                 return PRO_LK201_0;
      case '-': case '_': case CNTR('_'): return PRO_LK201_MINUS;
      case '=': case '+':                 return PRO_LK201_EQUAL;
      case '[': case '{': /* CNTR('[') */ return PRO_LK201_LEFTB;
      case ']': case '}': case CNTR(']'): return PRO_LK201_RIGHTB;
      case '\\':case '|': case CNTR('\\'):return PRO_LK201_BACKSL;
      case ';': case ':':                 return PRO_LK201_SEMI;
      case '\'':case '"':                 return PRO_LK201_QUOTE;
      case ',': case '<':                 return PRO_LK201_COMMA;
      case '.': case '>':                 return PRO_LK201_PERIOD;
      case '/': case '?':                 return PRO_LK201_SLASH;
      case KEY_BREAK:			  return PRO_LK201_DO; /* %%% */
      case KEY_DOWN:			  return PRO_LK201_DOWN;
      case KEY_UP:			  return PRO_LK201_UP;
      case KEY_LEFT:	case KEY_SLEFT:   return PRO_LK201_LEFT;
      case KEY_RIGHT:	case KEY_SRIGHT:  return PRO_LK201_RIGHT;
      case KEY_HOME:	case KEY_SHOME:   return PRO_LK201_SELECT; /* %%% */
      case KEY_BACKSPACE:		return PRO_LK201_DEL;
      case ESCAPE:			return PRO_LK201_HOLD;
      case CNTR_F1:
      case KEY_F(1):			return PRO_LK201_PRINT;
      case KEY_F(2):			return PRO_LK201_SETUP;
      case KEY_F(3):			return PRO_LK201_FFOUR;
      case KEY_F(4):			return PRO_LK201_BREAK;
      case KEY_F(5):			return PRO_LK201_INT;
      case KEY_F(6):			return PRO_LK201_RESUME;
      case KEY_F(7):			return PRO_LK201_CANCEL;
      case KEY_F(8):			return PRO_LK201_MAIN;
      case KEY_F(9):			return PRO_LK201_EXIT;
      case KEY_F(10):			return PRO_LK201_ESC;
      case KEY_F(11):			return PRO_LK201_BS;
      case KEY_F(12):			return PRO_LK201_LF;
      case KEY_F(13):			return PRO_LK201_DO;
      case KEY_F(14):			return PRO_LK201_HELP;
      case KEY_F(15):			return PRO_LK201_ADDOP;
      case KEY_DL:	case KEY_SDL:
      case KEY_IL:
      case KEY_DC:	case KEY_SDC:
      case KEY_IC:	case KEY_SIC:
      case KEY_EIC:
      case KEY_CLEAR:
      case KEY_EOS:
      case KEY_EOL:	case KEY_SEOL:
      case KEY_SF:
      case KEY_SR:
      case KEY_NPAGE:			return PRO_LK201_NEXT;
      case KEY_PPAGE:			return PRO_LK201_PREV;
      case KEY_STAB:
      case KEY_CTAB:
      case KEY_CATAB:
      case KEY_ENTER:
      case KEY_SRESET:
      case KEY_RESET:
      case KEY_PRINT:
      case KEY_LL:
      case KEY_A1:
      case KEY_A3:
      case KEY_B2:
      case KEY_C1:
      case KEY_C3:
      case KEY_BEG:	case KEY_SBEG:
      case KEY_CANCEL:	case KEY_SCANCEL:
      case KEY_CLOSE:
      case KEY_COMMAND:	case KEY_SCOMMAND:
      case KEY_COPY:	case KEY_SCOPY:
      case KEY_CREATE:	case KEY_SCREATE:
      case KEY_END:
      case KEY_EXIT:	case KEY_SEXIT:
      case KEY_FIND:	case KEY_SFIND:
      case KEY_HELP:	case KEY_SHELP:
      case KEY_MARK:
      case KEY_MESSAGE:	case KEY_SMESSAGE:
      case KEY_MOVE:	case KEY_SMOVE:
      case KEY_NEXT:	case KEY_SNEXT:
      case KEY_OPEN:
      case KEY_OPTIONS:	case KEY_SOPTIONS:
      case KEY_PREVIOUS: case KEY_SPREVIOUS:
      case KEY_REDO:	case KEY_SREDO:
      case KEY_REFERENCE:
      case KEY_REFRESH:
      case KEY_REPLACE:	case KEY_SREPLACE:
      case KEY_RESTART:
      case KEY_RESUME:	case KEY_SRSUME:
      case KEY_SAVE:	case KEY_SSAVE:
      case KEY_SELECT:
      case KEY_SEND:
      case KEY_SUSPEND:	case KEY_SSUSPEND:
      case KEY_UNDO:	case KEY_SUNDO:
      default:
	return PRO_NOCHAR;
   }
}

int pro_curses_keyboard_get ()
{
   return pro_menu(keyboard_get());
}

/* Initialize the display */

LOCAL int pro_screen_init_curses ()
{
   static int initialized = 0;

   if (!initialized)
   {
      initialized = 1;

      initscr(); cbreak(); noecho(); nonl(); start_color();
      if ((main_window = newwin(0, 0, 0, 0))==0)
	 return PRO_FAIL;
   }
   else
   {
      /* === TODO: Window resize stuff goes here? */
      /* Window resize really shouldn't be allowed (texthomer requires
       * 80x24 to work properly.)
       */
   }
   leaveok(main_window, TRUE); /* Ok to leave cursor when redrawing screen */
   nodelay(main_window, TRUE); /* wgetch() returns ERR if no chars */
   intrflush(main_window, TRUE); /* flush input if ^C is hit */
   keypad(main_window, TRUE); /* enable numeric keypad codes */
   curs_set(1); /* Select small cursor */
   curs_set(0); /* Or better still, no cursor */
   return PRO_SUCCESS;
}

int pro_curses_screen_init ()
{
   const char* term;
   static char termvar[256];

   /* TERM names the terminfo entry; COLORTERM (e.g. "truecolor")
    * is not a terminal type and must not be used as one. */
   if (!(term=getenv("TERM")) || !*term)
      term = "vt100";

   sprintf(termvar, "TERM=%.240s", term);
   putenv(termvar);

   if (!strncmp(term, "xterm", 5) ||
       !strncmp(term, "rxvt", 4))
      titlebar_ok = 1;
   else
      titlebar_ok = 0;

   if (getenv("TERM") && !strncmp(getenv("TERM"), "linux", 5))
      f1_equals_control_f1 = 1;

   if (pro_screen_init_curses()==PRO_FAIL)
   {
      fprintf(stderr, "pro_curses: trouble initializing ncurses.\n");
      return PRO_FAIL;
   }

   /* Clear image buffer */
   
   pro_curses_screen_clear();
   
   /* Invalidate display cache */
   
   pro_clear_mvalid();

   return PRO_SUCCESS;
}


void pro_curses_screen_close ()
{
   endwin();
}

/* Reset routine (called only once) */

void pro_curses_screen_reset ()
{
   /* %%% */
}


/* This function is called whenever the colormap mode changes.
   A new X11 colormap is loaded for private colormap modes,
   mvalid is cleared otherwise */

void pro_curses_mapchange ()
{
   /* === TODO: Support colors with ncurses? */
}

void pro_curses_colormap_write (int index, int rgb)
{
   /* === TODO: Support colors with ncurses? */
}


/* This is called whenever the scroll register changes */

void pro_curses_scroll ()
{
   /* Clear entire display cache for now %%% */
   pro_clear_mvalid();
}


/* This called every emulated vertical retrace */

#include "term_fonthash_curses.c"

/* Glyphs of the RT-11/Venix console font, harvested from a Venix
 * charset display.  The gperf table above covers the P/OS font;
 * these cells either miss it or match the wrong character. */
LOCAL const struct { unsigned char cell[20]; char ch; } extra_glyphs[] = {
   { {0,0,16,1,8,2,4,4,2,8,42,10,2,8,2,8,0,0,0,0}, 'A' },
   { {0,0,42,2,4,8,4,8,20,5,4,8,4,8,42,2,0,0,0,0}, 'B' },
   { {0,0,20,5,2,8,2,0,2,0,2,0,2,8,20,5,0,0,0,0}, 'C' },
   { {0,0,42,2,4,4,4,8,4,8,4,8,4,4,42,2,0,0,0,0}, 'D' },
   { {0,0,42,10,2,0,2,0,42,2,2,0,2,0,42,10,0,0,0,0}, 'E' },
   { {0,0,42,10,2,0,2,0,42,2,2,0,2,0,2,0,0,0,0,0}, 'F' },
   { {0,0,20,5,2,8,2,0,34,10,2,8,2,8,20,5,0,0,0,0}, 'G' },
   { {0,0,2,8,2,8,2,8,42,10,2,8,2,8,2,8,0,0,0,0}, 'H' },
   { {0,0,40,2,32,0,32,0,32,0,32,0,32,0,40,2,0,0,0,0}, 'I' },
   { {0,0,32,10,0,2,0,2,0,2,2,2,2,2,20,1,0,0,0,0}, 'J' },
   { {0,0,2,8,2,2,34,0,10,0,34,0,2,2,2,8,0,0,0,0}, 'K' },
   { {0,0,2,0,2,0,2,0,2,0,2,0,2,0,42,10,0,0,0,0}, 'L' },
   { {0,0,2,8,10,10,18,9,34,8,2,8,2,8,2,8,0,0,0,0}, 'M' },
   { {0,0,2,8,10,8,18,8,34,8,2,9,2,10,2,8,0,0,0,0}, 'N' },
   { {0,0,20,5,2,8,2,8,2,8,2,8,2,8,20,5,0,0,0,0}, 'O' },
   { {0,0,42,2,2,8,2,8,42,2,2,0,2,0,2,0,0,0,0,0}, 'P' },
   { {0,0,20,5,2,8,2,8,2,8,34,8,2,2,20,9,0,0,0,0}, 'Q' },
   { {0,0,42,2,2,8,2,8,42,2,2,2,2,4,2,8,0,0,0,0}, 'R' },
   { {0,0,20,5,2,8,2,0,20,5,0,8,2,8,20,5,0,0,0,0}, 'S' },
   { {0,0,42,10,32,0,32,0,32,0,32,0,32,0,32,0,0,0,0,0}, 'T' },
   { {0,0,2,8,2,8,2,8,2,8,2,8,2,8,20,5,0,0,0,0}, 'U' },
   { {0,0,2,8,2,8,2,8,4,4,8,2,16,1,32,0,0,0,0,0}, 'V' },
   { {0,0,2,8,2,8,34,8,34,8,18,9,10,10,4,4,0,0,0,0}, 'W' },
   { {0,0,4,4,8,2,16,1,32,0,16,1,8,2,4,4,0,0,0,0}, 'X' },
   { {0,0,2,8,4,4,8,2,16,1,32,0,32,0,32,0,0,0,0,0}, 'Y' },
   { {0,0,20,5,0,2,0,1,32,0,16,0,8,0,20,5,0,0,0,0}, 'Z' },
   { {0,0,0,0,0,0,40,2,0,4,20,5,2,4,20,9,0,0,0,0}, 'a' },
   { {0,0,2,0,2,0,42,2,2,4,2,4,2,4,42,2,0,0,0,0}, 'b' },
   { {0,0,0,0,0,0,20,5,2,0,2,0,2,0,20,5,0,0,0,0}, 'c' },
   { {0,0,0,4,0,4,20,5,2,4,2,4,2,4,20,5,0,0,0,0}, 'd' },
   { {0,0,0,0,0,0,20,5,2,8,42,10,2,0,20,5,0,0,0,0}, 'e' },
   { {0,0,32,2,16,0,16,0,42,2,16,0,16,0,16,0,0,0,0,0}, 'f' },
   { {0,0,0,0,0,0,20,5,2,4,2,4,2,4,20,5,0,4,40,2}, 'g' },
   { {0,0,2,0,2,0,42,2,2,4,2,4,2,4,2,4,0,0,0,0}, 'h' },
   { {0,0,16,0,0,0,20,0,16,0,16,0,16,0,20,1,0,0,0,0}, 'i' },
   { {0,0,0,1,0,0,16,1,0,1,0,1,0,1,0,1,42,0,0,0}, 'j' },
   { {0,0,4,0,4,0,4,4,4,1,20,0,4,1,4,4,0,0,0,0}, 'k' },
   { {0,0,20,0,16,0,16,0,16,0,16,0,16,0,20,1,0,0,0,0}, 'l' },
   { {0,0,0,0,0,0,20,5,34,8,34,8,34,8,34,8,0,0,0,0}, 'm' },
   { {0,0,0,0,0,0,42,2,2,4,2,4,2,4,2,4,0,0,0,0}, 'n' },
   { {0,0,0,0,0,0,20,5,2,8,2,8,2,8,20,5,0,0,0,0}, 'o' },
   { {0,0,0,0,0,0,42,2,2,4,2,4,2,4,42,2,2,0,2,0}, 'p' },
   { {0,0,0,0,0,0,40,10,4,8,4,8,4,8,40,10,0,8,0,8}, 'q' },
   { {0,0,0,0,0,0,18,5,10,0,2,0,2,0,2,0,0,0,0,0}, 'r' },
   { {0,0,0,0,0,0,20,5,2,0,20,5,0,8,20,5,0,0,0,0}, 's' },
   { {0,0,8,0,8,0,42,2,8,0,8,0,8,0,16,5,0,0,0,0}, 't' },
   { {0,0,0,0,0,0,2,4,2,4,2,4,2,4,20,9,0,0,0,0}, 'u' },
   { {0,0,0,0,0,0,2,8,4,4,8,2,16,1,32,0,0,0,0,0}, 'v' },
   { {0,0,0,0,0,0,2,8,34,8,18,9,10,10,4,4,0,0,0,0}, 'w' },
   { {0,0,0,0,0,0,2,2,4,1,16,0,4,1,2,2,0,0,0,0}, 'x' },
   { {0,0,0,0,0,0,2,8,4,4,8,2,16,1,32,0,16,0,8,0}, 'y' },
   { {0,0,0,0,0,0,42,2,0,1,16,0,4,0,42,2,0,0,0,0}, 'z' },
   { {0,0,16,1,4,4,2,8,2,8,2,8,4,4,16,1,0,0,0,0}, '0' },
   { {0,0,32,0,40,0,32,0,32,0,32,0,32,0,40,2,0,0,0,0}, '1' },
   { {0,0,20,5,2,8,0,8,0,2,32,0,8,0,42,10,0,0,0,0}, '2' },
   { {0,0,42,10,0,2,32,0,0,2,0,8,2,8,40,2,0,0,0,0}, '3' },
   { {0,0,32,2,16,2,8,2,4,2,42,10,0,2,0,2,0,0,0,0}, '4' },
   { {0,0,42,10,2,0,42,2,0,8,0,8,2,8,20,5,0,0,0,0}, '5' },
   { {0,0,32,0,16,0,8,0,20,5,2,8,2,8,20,5,0,0,0,0}, '6' },
   { {0,0,42,10,0,4,0,2,0,1,32,0,16,0,8,0,0,0,0,0}, '7' },
   { {0,0,20,5,2,8,2,8,20,5,2,8,2,8,20,5,0,0,0,0}, '8' },
   { {0,0,20,5,2,8,2,8,20,5,0,2,0,1,32,0,0,0,0,0}, '9' },
   { {0,0,0,0,0,0,0,0,0,0,0,0,40,0,40,0,0,0,0,0}, '.' },
   { {0,0,0,0,0,0,0,0,0,0,40,0,40,0,32,0,8,0,0,0}, ',' },
   { {0,0,0,0,40,0,40,0,0,0,0,0,40,0,40,0,0,0,0,0}, ':' },
   { {0,0,0,0,40,0,40,0,0,0,40,0,40,0,32,0,8,0,0,0}, ';' },
   { {0,0,32,0,32,0,32,0,32,0,32,0,0,0,32,0,0,0,0,0}, '!' },
   { {0,0,20,5,2,8,0,8,0,2,32,0,0,0,32,0,0,0,0,0}, '?' },
   { {0,0,0,2,0,1,32,0,32,0,32,0,0,1,0,2,0,0,0,0}, '(' },
   { {0,0,8,0,16,0,32,0,32,0,32,0,16,0,8,0,0,0,0,0}, ')' },
   { {0,0,40,2,8,0,8,0,8,0,8,0,8,0,40,2,0,0,0,0}, '[' },
   { {0,0,40,2,0,2,0,2,0,2,0,2,0,2,40,2,0,0,0,0}, ']' },
   { {0,0,0,5,32,0,32,0,8,0,32,0,32,0,0,5,0,0,0,0}, '{' },
   { {0,0,20,0,32,0,32,0,0,2,32,0,32,0,20,0,0,0,0,0}, '}' },
   { {0,0,0,2,32,0,8,0,2,0,8,0,32,0,0,2,0,0,0,0}, '<' },
   { {0,0,8,0,32,0,0,2,0,8,0,2,32,0,8,0,0,0,0,0}, '>' },
   { {0,0,40,2,2,8,34,10,18,8,34,10,2,0,40,10,0,0,0,0}, '@' },
   { {0,0,8,2,8,2,42,10,8,2,42,10,8,2,8,2,0,0,0,0}, '#' },
   { {0,0,10,4,10,2,0,1,32,0,16,0,8,10,4,10,0,0,0,0}, '%' },
   { {0,0,32,0,8,2,2,8,0,0,0,0,0,0,0,0,0,0,0,0}, '^' },
   { {0,0,0,0,8,2,16,1,42,10,16,1,8,2,0,0,0,0,0,0}, '*' },
   { {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,42,10,0,0}, '_' },
   { {0,0,0,0,32,0,32,0,42,10,32,0,32,0,0,0,0,0,0,0}, '+' },
   { {0,0,0,0,0,0,0,0,42,10,0,0,0,0,0,0,0,0,0,0}, '-' },
   { {0,0,0,0,0,0,42,10,0,0,42,10,0,0,0,0,0,0,0,0}, '=' },
   { {0,0,0,4,0,2,0,1,32,0,16,0,8,0,4,0,0,0,0,0}, '/' },
   { {0,0,20,0,34,8,0,5,0,0,0,0,0,0,0,0,0,0,0,0}, '~' },
};

LOCAL int lookup_extra_glyph (uchar *fontcell)
{
   unsigned int n;
   for (n = 0; n < sizeof(extra_glyphs)/sizeof(extra_glyphs[0]); n++)
   {
      int k, match = 1;
      for (k = 0; k < 20; k++)
         if (fontcell[k] - '0' != extra_glyphs[n].cell[k]) { match = 0; break; }
      if (match) return extra_glyphs[n].ch;
   }
   return 0;
}

/* Extract one 12x10 character cell at pixel offset xshift from the
 * left edge and yoff scanlines below the row top.  P/OS text starts
 * 32 pixels in; RT-11 and Venix start at the left edge, with the
 * glyphs sitting lower in the cell. */
LOCAL void extract_cell (int rowbase, int x, int xshift, int yoff,
                         uchar *fontcell)
{
   int i, b;
   for (i = 0; i < PRO_FONT_SCANLINES; i++)
   {
      int row = (rowbase + (yoff + i) * (PRO_VID_SCRWIDTH/16))
                & PRO_VID_VADDR_MASK;
      int bits = 0;
      for (b = 0; b < 12; b++)
      {
         int px = xshift + x*12 + b;
         if (px >= 0 && px < PRO_VID_SCRWIDTH &&
             (PRO_VRAM[0][row + px/16] >> (px % 16)) & 1)
            bits |= 1 << b;
      }
      fontcell[i*2]   = '0' + (bits & 0x3F);
      fontcell[i*2+1] = '0' + ((bits >> 6) & 0x3F);
   }
   fontcell[PRO_FONT_SCANLINES*2] = '\0';
}

LOCAL int decode_cell (uchar *fontcell, int *bold, int *reverse)
{
   int hashed = lookup_extra_glyph(fontcell);
   *bold = 0; *reverse = 0;
   if (hashed) return hashed;
   hashed = hash(fontcell);
   if (hashed > 511) { hashed -= 512; *reverse = 1; }
   if (hashed > 255) { hashed -= 256; *bold = 1; }
   switch (hashed)
   {
      case 0: return ' ';
      case 30: return ACS_BLOCK;
      case 128: return ACS_DIAMOND;
      case 129: return ACS_CKBOARD;
      case 134: return ACS_DEGREE;
      case 135: return ACS_PLMINUS;
      case 138: return ACS_LRCORNER;
      case 139: return ACS_URCORNER;
      case 140: return ACS_ULCORNER;
      case 141: return ACS_LLCORNER;
      case 142: return ACS_PLUS;
      case 143: return ACS_S1;
#ifdef ACS_S3
      case 144: return ACS_S3;
#endif
      case 145: return ACS_HLINE;
#ifdef ACS_S7
      case 146: return ACS_S7;
#endif
      case 147: return ACS_S9;
      case 148: return ACS_LTEE;
      case 149: return ACS_RTEE;
      case 150: return ACS_BTEE;
      case 151: return ACS_TTEE;
      case 152: return ACS_VLINE;
#ifdef ACS_LEQUAL
      case 153: return ACS_LEQUAL;
#endif
#ifdef ACS_GEQUAL
      case 154: return ACS_GEQUAL;
#endif
#ifdef ACS_PI
      case 155: return ACS_PI;
#endif
#ifdef ACS_NEQUAL
      case 156: return ACS_NEQUAL;
#endif
#ifdef ACS_STERLING
      case 157: return ACS_STERLING;
#endif
      case 158: return ACS_BULLET;
      default:
         if (hashed >= ' ' && hashed <= '~') return hashed;
         /* Not text: graphics.  Show pixel density instead of '#'
          * so bitmap demos stay recognisable in a text terminal. */
         {
            int k, bits = 0;
            for (k = 0; k < 20; k++)
            {
               int v = fontcell[k] - '0';
               while (v) { bits += v & 1; v >>= 1; }
            }
            if (bits == 0) return ' ';
            if (bits < 8) return '.';
            if (bits < 24) return ACS_CKBOARD;
            return ACS_BLOCK;
         }
   }
}


void pro_curses_screen_update ()
{
   int x, y, i;
   int vindex = vmem(0);
   int need_update = 0;

   /* Check whether screen has been blanked */
   
   if ((pro_vid_p1c & PRO_VID_P1_HRS) == PRO_VID_P1_OFF)
   {
      if (pro_screen_blank == 0)
      {
	 /* Blank the screen */
	 /* %%% */
	 pro_curses_screen_clear();
	 pro_screen_blank = 1;
      }
   }
   else
   {
      if (pro_screen_blank == 1)
      {
	 /* Unblank the screen */

	 pro_clear_mvalid();
	 pro_screen_blank = 0;
      }
   }

   /* Redraw portions of screen that have changed */
#ifdef TEXT_PIXEL_ZOOM
   /* Experimental mode with 1-character per pixel */
   for (y=0; y<PRO_VID_SCRHEIGHT; y++)
   {
      int invalid = 0;

      if (pro_vid_mvalid[cmem(vindex)] == 0)
      {
	 pro_vid_mvalid[cmem(vindex)] = 1;
	 invalid = 1; /* If any row has a change, redo this line of text */
      }
      if (invalid)
      {
	 need_update = 1;
	 for(i=0; i<(PRO_VID_SCRWIDTH/16); i++)
	 {
	    int vpix;
	    int vpixs = i * 16;
	    int vpixe = vpixs + 16;
	    
	    int vdata0 = PRO_VRAM[0][vindex+i];
	    int vdata1 = PRO_VRAM[1][vindex+i] << 1;
	    int vdata2 = PRO_VRAM[2][vindex+i] << 2;
	    
	    for(vpix=vpixs; vpix<vpixe; vpix++)
	    {
	       int cindex = (vdata2 & 04) | (vdata1 & 02) | (vdata0 & 01);
	       int color = cindex; /* pro_lut[cindex]; === */
	       
	       mvwaddch(main_window, y, vpix-8-2*12, color>0?'*':' ');
	       
	       vdata0 = vdata0 >> 1;
	       vdata1 = vdata1 >> 1;
	       vdata2 = vdata2 >> 1;
	    }
	 }
      }	 
      vindex = (vindex + (PRO_VID_SCRWIDTH/16)) & PRO_VID_VADDR_MASK;
   }
#else
   {
      /* Pick the text alignment that decodes best.  P/OS starts
       * 32 pixels in; RT-11/Venix at the left edge, glyphs lower. */
      static const int aligns[][2] = { {32,0}, {0,0}, {0,1}, {0,2} };
      int best = 0, bestscore = -1, a;
      int base = vindex;
      for (a = 0; a < 4; a++)
      {
         int score = 0, yy, xx;
         for (yy = 0; yy < PRO_VID_SCRHEIGHT/PRO_FONT_SCANLINES; yy++)
            for (xx = 0; xx < 80; xx++)
            {
               uchar fontcell[PRO_FONT_SCANLINES*2 + 1];
               int bold, reverse, ch, k, any = 0;
               extract_cell((base + yy*10*(PRO_VID_SCRWIDTH/16))
                            & PRO_VID_VADDR_MASK,
                            xx, aligns[a][0], aligns[a][1], fontcell);
               for (k = 0; k < 20; k++)
                  if (fontcell[k] != '0') any = 1;
               if (!any) continue;
               ch = decode_cell(fontcell, &bold, &reverse);
               if (ch >= ' ' && ch <= '~') score++;
            }
         if (score > bestscore) { bestscore = score; best = a; }
      }
      for (y = 0; y < PRO_VID_SCRHEIGHT/PRO_FONT_SCANLINES; y++)
      {
         int rowbase = (base + y*10*(PRO_VID_SCRWIDTH/16))
                       & PRO_VID_VADDR_MASK;
         for (i = 0; i < 10; i++)
         {
            if (!pro_vid_mvalid[cmem(vindex)])
            {
               pro_vid_mvalid[cmem(vindex)] = 1;
               need_update = 1;
            }
            vindex = (vindex + (PRO_VID_SCRWIDTH/16))
                     & PRO_VID_VADDR_MASK;
         }
         for (x = 0; x < 80; x++)
         {
            uchar fontcell[PRO_FONT_SCANLINES*2 + 1];
            int bold, reverse, ch;
            extract_cell(rowbase, x, aligns[best][0], aligns[best][1],
                         fontcell);
            ch = decode_cell(fontcell, &bold, &reverse);
            mvwaddch(main_window, y, x,
                     ch|(bold?A_BOLD:0)|(reverse?A_REVERSE:0));
         }
      }
      need_update = 1;
   }
#endif

   /* Flush the changes to the screen */

   if (need_update) update();
}


/* Set keyboard bell volume */

void pro_curses_keyboard_bell_vol (int vol)
{
   /* Not implemented for curses */
}


/* Sound keyboard bell */

void pro_curses_keyboard_bell ()
{
   fputc('\a', stderr);
}


/* Turn off auto-repeat */

void pro_curses_keyboard_auto_off ()
{
   /* Not implemented for curses */
}


/* Turn on auto-repeat */

void pro_curses_keyboard_auto_on ()
{
   /* Not implemented for curses */
}


/* Turn off keyclick */

void pro_curses_keyboard_click_off ()
{
   /* Not implemented for curses */
}


/* Turn on keyclick */

void pro_curses_keyboard_click_on ()
{
   /* Not implemented for curses */
}

void pro_curses_overlay_print(int x, int y, int xnor, int font, char *text)
{
   if (!overlay_window) return;
   if (font) wattron(overlay_window, A_BOLD);
   wmove(overlay_window, y, x);
   for (; *text; text++)
   {
      if (*text == ' ' && xnor==1)
      {
	 chtype ch = winch(overlay_window);
	 waddch(overlay_window, ch^A_REVERSE);
      }
      else if (' ' <= *text && *text <= '~')
      {
	 waddch(overlay_window, *text);
      }
      else switch (*text)
      {
	 case 24: waddch(overlay_window, ACS_ULCORNER); break;
	 case 25:
	 case 29: waddch(overlay_window, ACS_HLINE); break;
	 case 26: waddch(overlay_window, ACS_URCORNER); break;
	 case 27: 
	 case 31: waddch(overlay_window, ACS_VLINE); break;
	 case 30: waddch(overlay_window, ACS_LLCORNER); break;
	 case 28: waddch(overlay_window, ACS_LRCORNER); break;
	 default: waddch(overlay_window, ACS_BLOCK); break;
      }
   }
   if (font) wattroff(overlay_window, A_BOLD);
   update();
   return;
}

void pro_curses_overlay_disable ()
{
   if (!overlay_window) return;
   delwin(overlay_window);
   overlay_window = 0;
   touchwin(main_window);
   update();
}

void pro_curses_overlay_enable ()
{
   pro_curses_overlay_disable();
   overlay_window = newwin(0, 0, 0, 0);
}


/* Initialize this driver */
void pro_curses_gfx_driver_init ()
{
	printf("Xhomer (n)curses Driver\r\n");
}


/* Graphic driver info and description */
pro_gfx_driver_t	pro_curses_driver = {
	{"Xhomer (n)curses Driver"},
	pro_curses_gfx_driver_init,

	pro_curses_keyboard_get,
	pro_curses_keyboard_click_on,
	pro_curses_keyboard_click_off,
	pro_curses_keyboard_auto_on,
	pro_curses_keyboard_auto_off,
	pro_curses_keyboard_bell,
	pro_curses_keyboard_bell_vol,

	pro_curses_overlay_enable,
	pro_curses_overlay_disable,
	pro_curses_overlay_print,

	pro_curses_screen_init,
	pro_curses_screen_close,
	pro_curses_screen_title,
	pro_curses_screen_update,
	pro_curses_screen_reset,
	pro_curses_scroll,

	pro_curses_mapchange,
	pro_curses_colormap_write
};

#endif /* HAS_CURSES */

#endif
