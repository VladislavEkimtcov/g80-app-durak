# -*- coding: utf-8 -*-
"""Durak Card Game — Genesis G80 Front Display (1280x720).

Runs on the head unit: Python 2.6+ / 2.7 / 3.x, PyGTK (gtk/gobject) + Cairo.
Static, event-driven UI: 0% idle CPU, zero-lag instant vector rendering.
Features:
- Classic Russian Podkidnoy Durak against an AI Bot.
- Redesigned driver-friendly cockpit UI: large cards, high-contrast readable elements.
- CPU opponent stack display ("CPU 6x" with 3D stacked deck icon).
- Communal deck with card counter and large vector trump suit emblem.
- Dynamic directional battle indicator: Green ▲ Attacking vs Red ▼ Defending.
- Big touch targets in opposite corners: TAKE (bottom-left) and PASS/DONE (bottom-right).
- Submenu modal for Player Record, New Game, Language toggle, and Quit.
- Dedicated CCP jog controls: Left/Right to pick cards, UP to send card or accept turn end,
  DOWN to take incoming cards, and Center Jog Push ignored (preventing DIS menu flashes).
"""
import fcntl
import math
import os
import random
import struct
import sys
import time

try:
    import gtk
    import gobject
except ImportError:
    gtk = None
    gobject = None

try:
    import cairo
except ImportError:
    cairo = None

# Support relative import of durak_engine
here = os.path.dirname(os.path.abspath(__file__))
if here not in sys.path:
    sys.path.insert(0, here)

from durak_engine import (
    Card, DurakGame, DurakAI, SUITS, SUIT_NAMES, SUIT_SYMBOLS, SUIT_COLORS,
    RANK_VALUES, RANKS_ORDER
)

# ---------------------------------------------------------------- Configuration
FRONT_W = 1280
FRONT_H = 720
MODE = os.environ.get('DURAK_MODE', 'play')         # 'play' or 'autoplay'
SHOTF = os.environ.get('DURAK_SHOT', '')            # Screenshot path
RESULTF = os.environ.get('DURAK_RESULT', '')        # Test result output
LOGF = os.environ.get('DURAK_LOG', '')              # Log output
AUTOPLAY_MAX_MOVES = int(os.environ.get('DURAK_MOVES', '60') or 60)
SECONDS = int(os.environ.get('DURAK_SECONDS', '0') or 0)
BOT_DELAY_MS = int(os.environ.get('DURAK_BOT_DELAY', '0') or 0)  # 0 = instant moves
SAVEF = os.environ.get('DURAK_SAVE', '')

# Big Card Dimensions for Front Cockpit Viewing
HAND_CW = 112
HAND_CH = 162
TABLE_CW = 98
TABLE_CH = 142
CARD_R = 8

STRINGS = {
    'en': {
        'cpu_label': "CPU",
        'deck_label': "DECK",
        'trump_label': "TRUMP",
        'attacking': "ATTACKING",
        'defending': "DEFENDING",
        'taking': "TAKING CARDS",
        'table_ready': "Your turn \u2014 Select a card and press UP (or tap table)",
        'waiting_bot': "Bot is thinking...",
        'pass_done': "PASS / DONE",
        'pass_sub': "End Turn (UP)",
        'take_cards': "TAKE CARDS",
        'take_sub': "Pick Up (DOWN)",
        'menu_btn': "\u2630 MENU",
        'menu_title': "PAUSE & MENU",
        'resume': "RESUME GAME",
        'new_game': "NEW GAME",
        'quit': "QUIT TO CAR",
        'record': "PLAYER RECORD",
        'wins': "Wins: %d",
        'losses': "Losses: %d",
        'draws': "Draws: %d",
        'win_rate': "Win Rate: %d%%",
        'lang_label': "Language: ENGLISH",
        'game_win': "VICTORY! You won the game!",
        'game_loss': "DEFEAT! Bot won the game.",
        'game_draw': "DRAW! Game over.",
        'suits': {'S': "SPADES", 'C': "CLUBS", 'D': "DIAMONDS", 'H': "HEARTS"},
    },
    'ru': {
        'cpu_label': u"\u0411\u041e\u0422",
        'deck_label': u"\u041a\u041e\u041b\u041e\u0414\u0410",
        'trump_label': u"\u041a\u041e\u0417\u042b\u0420\u042c",
        'attacking': u"\u0410\u0422\u0410\u041a\u0423\u0415\u0422\u0415",
        'defending': u"\u0417\u0410\u0429\u0418\u0422\u0410",
        'taking': u"\u0411\u0415\u0420\u0401\u0422 \u041a\u0410\u0420\u0422\u042b",
        'table_ready': u"\u0412\u0430\u0448 \u0445\u043e\u0434 \u2014 \u0412\u044b\u0431\u0435\u0440\u0438\u0442\u0435 \u043a\u0430\u0440\u0442\u0443 \u0438 \u0412\u0412\u0415\u0420\u0425",
        'waiting_bot': u"\u0411\u043e\u0442 \u0434\u0443\u043c\u0430\u0435\u0442...",
        'pass_done': u"\u0411\u0418\u0422\u041e / \u041f\u0410\u0421",
        'pass_sub': u"\u0417\u0430\u0432\u0435\u0440\u0448\u0438\u0442\u044c (\u0412\u0412\u0415\u0421)",
        'take_cards': u"\u0412\u0417\u042f\u0422\u042c",
        'take_sub': u"\u0417\u0430\u0431\u0440\u0430\u0442\u044c (\u0412\u041d\u0418\u0417)",
        'menu_btn': u"\u2630 \u041c\u0415\u041d\u042e",
        'menu_title': u"\u041f\u0410\u0423\u0417\u0410 \u0418 \u041c\u0415\u041d\u042e",
        'resume': u"\u041f\u0420\u041e\u0414\u041e\u041b\u0416\u0418\u0422\u042c",
        'new_game': u"\u041d\u041e\u0412\u0410\u042f \u0418\u0413\u0420\u0410",
        'quit': u"\u0412\u042b\u0425\u041e\u0414 \u0412 \u041c\u0415\u041d\u042e",
        'record': u"\u0421\u0422\u0410\u0422\u0418\u0421\u0422\u0418\u041a\u0410",
        'wins': u"\u041f\u043e\u0431\u0435\u0434\u044b: %d",
        'losses': u"\u041f\u043e\u0440\u0430\u0436\u0435\u043d\u0438\u044f: %d",
        'draws': u"\u041d\u0438\u0447\u044c\u0438: %d",
        'win_rate': u"\u041f\u043e\u0431\u0435\u0434\u044b: %d%%",
        'lang_label': u"\u042f\u0437\u044b\u043a: \u0420\u0423\u0421\u0421\u041a\u0418\u0419",
        'game_win': u"\u041f\u041e\u0411\u0415\u0414\u0410! \u0412\u044b \u0432\u044b\u0438\u0433\u0440\u0430\u043b\u0438!",
        'game_loss': u"\u041f\u041e\u0420\u0410\u0416\u0415\u041d\u0418\u0415! \u0411\u043e\u0442 \u0432\u044b\u0438\u0433\u0440\u0430\u043b.",
        'game_draw': u"\u041d\u0418\u0427\u042c\u042f! \u0418\u0433\u0440\u0430 \u043e\u043a\u043e\u043d\u0447\u0435\u043d\u0430.",
        'suits': {'S': u"\u041f\u0418\u041a\u0418", 'C': u"\u0422\u0420\u0415\u0424\u042b",
                  'D': u"\u0411\u0423\u0411\u041d\u042b", 'H': u"\u0427\u0415\u0420\u0412\u042b"},
    }
}


def u_str(s):
    if isinstance(s, unicode):
        return s.encode('utf-8')
    return str(s)


def log(msg):
    if not LOGF:
        return
    try:
        f = open(LOGF, 'a')
        f.write('[%s] %s\n' % (time.strftime('%H:%M:%S'), msg))
        f.close()
    except Exception:
        pass


def rounded_rect(cr, x, y, w, h, r):
    """Draws a rounded rectangle path in Cairo."""
    cr.new_sub_path()
    cr.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    cr.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    cr.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    cr.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
    cr.close_path()


# ---------------------------------------------------------------- Vector Suit Drawing
def draw_suit_path(cr, suit, cx, cy, size):
    """Draws procedural vector suit symbol in Cairo (font-independent)."""
    s = size / 20.0
    cr.save()
    cr.translate(cx, cy)
    cr.scale(s, s)

    if suit == 'D':  # Diamond
        cr.new_path()
        cr.move_to(0, -10)
        cr.line_to(7.5, 0)
        cr.line_to(0, 10)
        cr.line_to(-7.5, 0)
        cr.close_path()
        cr.fill()

    elif suit == 'H':  # Heart
        cr.new_path()
        cr.move_to(0, 8)
        cr.curve_to(-1, 6, -9, 0, -9, -4.5)
        cr.curve_to(-9, -8.5, -4.5, -9.5, 0, -5)
        cr.curve_to(4.5, -9.5, 9, -8.5, 9, -4.5)
        cr.curve_to(9, 0, 1, 6, 0, 8)
        cr.close_path()
        cr.fill()

    elif suit == 'S':  # Spade
        cr.new_path()
        cr.move_to(0, -9)
        cr.curve_to(1, -7, 9, -1, 9, 3.5)
        cr.curve_to(9, 7.5, 4.5, 8.5, 2, 6)
        cr.line_to(2, 9)
        cr.line_to(4, 10)
        cr.line_to(-4, 10)
        cr.line_to(-2, 9)
        cr.line_to(-2, 6)
        cr.curve_to(-4.5, 8.5, -9, 7.5, -9, 3.5)
        cr.curve_to(-9, -1, -1, -7, 0, -9)
        cr.close_path()
        cr.fill()

    elif suit == 'C':  # Club
        cr.new_path()
        cr.arc(0, -4, 4.2, 0, 2 * math.pi)
        cr.fill()
        cr.arc(-4.5, 3, 4.2, 0, 2 * math.pi)
        cr.fill()
        cr.arc(4.5, 3, 4.2, 0, 2 * math.pi)
        cr.fill()
        cr.new_path()
        cr.move_to(-1.5, 2)
        cr.line_to(1.5, 2)
        cr.line_to(3.5, 10)
        cr.line_to(-3.5, 10)
        cr.close_path()
        cr.fill()

    cr.restore()


# ---------------------------------------------------------------- Dial Reader
EV_REL_TYPE = 2
EVFMT, EVSZ = 'llHHi', struct.calcsize('llHHi')


class DialReader(object):
    """Reads jog-dial encoder events via evdev if available."""

    def __init__(self):
        self.fd = None
        self.detents = 0
        self.device = ''
        for path in self._candidates():
            try:
                self.fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
                self.device = path
                log("DialReader: opened %s" % path)
                break
            except OSError:
                continue
        if self.fd is None:
            log("DialReader: no rotary encoder device found")

    def _candidates(self):
        yield '/dev/input/micom/rotary_encoders'
        try:
            names = os.listdir('/dev/input')
        except OSError:
            return
        for name in names:
            if not name.startswith('event'):
                continue
            path = os.path.join('/dev/input', name)
            try:
                fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
            except OSError:
                continue
            buf = '\0' * 256
            try:
                buf = fcntl.ioctl(fd, 0x80004506 | (256 << 16), buf)  # EVIOCGNAME
            except Exception:
                buf = ''
            try:
                os.close(fd)
            except OSError:
                pass
            if isinstance(buf, str) and 'rotary' in buf.lower():
                yield path

    def drain(self):
        if self.fd is None:
            return 0
        total = 0
        try:
            buf = os.read(self.fd, 512)
        except OSError:
            return 0
        for i in range(0, len(buf) - EVSZ + 1, EVSZ):
            try:
                _, _, ty, code, val = struct.unpack(EVFMT, buf[i:i + EVSZ])
            except struct.error:
                continue
            if ty == EV_REL_TYPE and code == 1:
                total += val
        self.detents += total
        return total


# ---------------------------------------------------------------- Main Durak UI
class DurakApp(object):
    """Main graphical application for Durak on Genesis G80 DIS."""

    def __init__(self):
        self.W = FRONT_W
        self.H = FRONT_H
        self.game = DurakGame()
        self.bot_ai = DurakAI(DurakGame.BOT)
        self.p_ai = DurakAI(DurakGame.PLAYER)  # Used in autoplay mode
        self.selected_idx = 0                  # Selected card index in player's hand
        self.dial = DialReader()
        self.quitting = False
        self.autoplay_moves = 0
        self.show_menu = False                 # Submenu modal overlay
        self.lang = os.environ.get('DURAK_LANG', 'en')  # 'en' or 'ru'
        self.t0 = time.time()
        self.result = {'PASS': 'FAIL', 'ROUNDS': 0, 'WINNER': 'NONE'}

        # Stats
        self.stats = {'wins': 0, 'losses': 0, 'draws': 0}
        self.load_stats()

        if gtk is None:
            return

        self.win = gtk.Window(gtk.WINDOW_POPUP)
        self.win.set_default_size(self.W, self.H)
        self.win.move(0, 0)
        self.win.add_events(
            gtk.gdk.BUTTON_PRESS_MASK | gtk.gdk.BUTTON_RELEASE_MASK |
            gtk.gdk.POINTER_MOTION_MASK | gtk.gdk.KEY_PRESS_MASK
        )
        self.win.connect('map-event', self._on_map)

        self.area = gtk.DrawingArea()
        self.area.set_size_request(self.W, self.H)
        self.area.add_events(
            gtk.gdk.BUTTON_PRESS_MASK | gtk.gdk.BUTTON_RELEASE_MASK |
            gtk.gdk.POINTER_MOTION_MASK | gtk.gdk.KEY_PRESS_MASK
        )
        self.win.add(self.area)

        self.area.connect('expose-event', self.on_expose)
        # With active pointer grab, events deliver to the grab window (self.win).
        # We hook both to guarantee event reception.
        self.win.connect('button-press-event', self.on_click)
        self.area.connect('button-press-event', self.on_click)
        self.win.connect('button-release-event', self.on_release)
        self.area.connect('button-release-event', self.on_release)
        self.win.connect('motion-notify-event', self.on_motion)
        self.area.connect('motion-notify-event', self.on_motion)
        self.win.connect('key-press-event', self.on_key)
        self.area.connect('key-press-event', self.on_key)
        self.win.connect('destroy', lambda w: self.quit())

        self.kb_grabbed = False
        self.ptr_grabbed = False
        self.ticks = 0

        # Off-screen software Cairo backbuffer & surface caches:
        if cairo is not None:
            self.back = cairo.ImageSurface(cairo.FORMAT_ARGB32, self.W, self.H)
            self.backcr = cairo.Context(self.back)
            self.card_backs = {}
            self.card_blanks = {}
            self.flag_surfs = {}
            self.felt_surf = self._init_felt_surf()
        else:
            self.back = None
            self.backcr = None
            self.card_backs = {}
            self.card_blanks = {}
            self.flag_surfs = {}
            self.felt_surf = None

        self.win.show_all()
        self.win.set_keep_above(True)
        if self.win.window:
            self.win.window.raise_()

        # Input grab and polling (20 Hz = 50ms)
        gobject.timeout_add(50, self.poll_input)

        # Bot trigger check
        if MODE == 'autoplay':
            gobject.timeout_add(max(50, BOT_DELAY_MS), self.check_bot_turn)
        else:
            self.after_player_move()

        if SECONDS > 0:
            gobject.timeout_add(SECONDS * 1000, self._timeout_quit)

    def _on_map(self, widget, event):
        if widget.window is not None:
            widget.window.raise_()
            try:
                r = gtk.gdk.keyboard_grab(widget.window, False)
                self.kb_grabbed = (r == gtk.gdk.GRAB_SUCCESS)
                log('keyboard grab: %s' % ('ok' if self.kb_grabbed else str(r)))
            except Exception as e:
                log('keyboard grab error: %r' % (e,))
            try:
                mask = (gtk.gdk.BUTTON_PRESS_MASK | gtk.gdk.BUTTON_RELEASE_MASK |
                        gtk.gdk.POINTER_MOTION_MASK)
                r = gtk.gdk.pointer_grab(widget.window, False, mask)
                self.ptr_grabbed = (r == gtk.gdk.GRAB_SUCCESS)
                log('pointer grab: %s' % ('ok' if self.ptr_grabbed else str(r)))
            except Exception as e:
                log('pointer grab error: %r' % (e,))
        return False

    def load_stats(self):
        if not SAVEF or not os.path.isfile(SAVEF):
            return
        try:
            f = open(SAVEF, 'r')
            for line in f:
                parts = line.strip().split('=')
                if len(parts) == 2:
                    k, v = parts[0].strip(), int(parts[1].strip() or 0)
                    if k in self.stats:
                        self.stats[k] = v
            f.close()
        except Exception:
            pass

    def save_stats(self):
        if not SAVEF:
            return
        try:
            f = open(SAVEF + '.tmp', 'w')
            for k, v in sorted(self.stats.items()):
                f.write("%s=%d\n" % (k, v))
            f.close()
            os.rename(SAVEF + '.tmp', SAVEF)
        except Exception:
            pass

    def _timeout_quit(self):
        self.quit()
        return False

    def poll_input(self):
        if self.quitting:
            return False
        self.ticks += 1
        if self.win.window is not None:
            if self.ticks % 5 == 0:
                self.win.window.raise_()
            if not self.kb_grabbed:
                try:
                    r = gtk.gdk.keyboard_grab(self.win.window, False)
                    if r == gtk.gdk.GRAB_SUCCESS:
                        self.kb_grabbed = True
                        log('keyboard grab acquired')
                except Exception:
                    pass
            if not self.ptr_grabbed:
                try:
                    mask = (gtk.gdk.BUTTON_PRESS_MASK | gtk.gdk.BUTTON_RELEASE_MASK |
                            gtk.gdk.POINTER_MOTION_MASK)
                    r = gtk.gdk.pointer_grab(self.win.window, False, mask)
                    if r == gtk.gdk.GRAB_SUCCESS:
                        self.ptr_grabbed = True
                        log('pointer grab acquired')
                except Exception:
                    pass

        # Poll jog dial detents
        det = self.dial.drain()
        if det != 0 and not self.show_menu:
            log("Jog dial detents: %+d" % det)
            p_hand = self.game.hands[DurakGame.PLAYER]
            if p_hand:
                self.selected_idx = (self.selected_idx + det) % len(p_hand)
                self.area.queue_draw()
        return True

    def check_bot_turn(self):
        """Timer callback that allows the Bot or Autoplay to execute a move."""
        if self.quitting or self.game.game_over:
            return True

        act_p = self.game.active_player()

        if MODE == 'autoplay':
            self.autoplay_moves += 1
            if act_p == DurakGame.PLAYER:
                action_tuple = self.p_ai.decide_move(self.game)
                action = action_tuple[0]
                if action == 'attack':
                    self.game.attack(DurakGame.PLAYER, action_tuple[1])
                elif action == 'defend':
                    self.game.defend(DurakGame.PLAYER, action_tuple[1], action_tuple[2])
                elif action == 'take':
                    self.game.take(DurakGame.PLAYER)
                elif action == 'pass':
                    self.game.pass_turn(DurakGame.PLAYER)
            else:
                action_tuple = self.bot_ai.decide_move(self.game)
                act = action_tuple[0]
                if act == 'attack':
                    self.game.attack(DurakGame.BOT, action_tuple[1])
                elif act == 'defend':
                    self.game.defend(DurakGame.BOT, action_tuple[1], action_tuple[2])
                elif act == 'take':
                    self.game.take(DurakGame.BOT)
                elif act == 'pass':
                    self.game.pass_turn(DurakGame.BOT)

            self.area.queue_draw()

            if self.game.game_over or self.autoplay_moves >= AUTOPLAY_MAX_MOVES:
                self.result['PASS'] = 'PASS'
                self.result['ROUNDS'] = self.game.bout_count
                self.result['WINNER'] = 'PLAYER' if self.game.winner == 0 else ('BOT' if self.game.winner == 1 else 'DRAW')
                self.save_shot()
                self.write_result()
                gobject.timeout_add(1500, self.quit)
                return False

            return True

        # Interactive Mode: Execute bot move if bot is active
        if act_p == DurakGame.BOT:
            action_tuple = self.bot_ai.decide_move(self.game)
            act = action_tuple[0]
            if act == 'attack':
                self.game.attack(DurakGame.BOT, action_tuple[1])
            elif act == 'defend':
                self.game.defend(DurakGame.BOT, action_tuple[1], action_tuple[2])
            elif act == 'take':
                self.game.take(DurakGame.BOT)
            elif act == 'pass':
                self.game.pass_turn(DurakGame.BOT)

            if self.game.game_over:
                if self.game.winner == DurakGame.PLAYER:
                    self.stats['wins'] += 1
                elif self.game.winner == DurakGame.BOT:
                    self.stats['losses'] += 1
                else:
                    self.stats['draws'] += 1
                self.save_stats()

            self.area.queue_draw()

        return True

    def step_bot(self):
        """Execute bot turn instantly without delay or animation."""
        if self.quitting or self.game.game_over:
            return
        act_p = self.game.active_player()
        if act_p == DurakGame.BOT:
            action_tuple = self.bot_ai.decide_move(self.game)
            act = action_tuple[0]
            if act == 'attack':
                self.game.attack(DurakGame.BOT, action_tuple[1])
            elif act == 'defend':
                self.game.defend(DurakGame.BOT, action_tuple[1], action_tuple[2])
            elif act == 'take':
                self.game.take(DurakGame.BOT)
            elif act == 'pass':
                self.game.pass_turn(DurakGame.BOT)

            if self.game.game_over:
                if self.game.winner == DurakGame.PLAYER:
                    self.stats['wins'] += 1
                elif self.game.winner == DurakGame.BOT:
                    self.stats['losses'] += 1
                else:
                    self.stats['draws'] += 1
                self.save_stats()

    def after_player_move(self):
        """Processes state change immediately or via timer."""
        if BOT_DELAY_MS == 0:
            self.step_bot()
            if self.area:
                self.area.queue_draw()
        else:
            if self.area:
                self.area.queue_draw()
            gobject.timeout_add(BOT_DELAY_MS, self.check_bot_turn)

    def toggle_lang(self):
        self.lang = 'ru' if self.lang == 'en' else 'en'
        log("Language toggled to %s" % self.lang)
        self.area.queue_draw()

    # ------------------------------------------------------------ Input Events
    def on_key(self, widget, event):
        key = gtk.gdk.keyval_name(event.keyval)
        log("Key pressed: %s" % key)
        p_hand = self.game.hands[DurakGame.PLAYER]

        # 1. Jog Dial Center Push -> MUST DO NOTHING (Prevents DIS menu / projection flashing)
        if key in ('Return', 'space', 'KP_0', 'KP_Insert', 'Select', 'KP_Enter'):
            log("Center jog push ignored by design")
            return True

        # 2. CCP Menu / Back / Home / Escape -> Toggle Submenu
        if key in ('Escape', 'BackSpace', 'j', 'k', 'l', 'KP_Delete', 'KP_Decimal'):
            self.show_menu = not self.show_menu
            self.area.queue_draw()
            return True

        # If Submenu is active, handle simple keys
        if self.show_menu:
            if key in ('q', 'Q'):
                self.quit()
                return True
            elif key in ('n', 'N'):
                self.new_game()
                self.show_menu = False
                return True
            elif key in ('l', 'L'):
                self.toggle_lang()
                return True
            return True

        # 3. CCP Left / Right (or dial tilt) -> Pick cards
        if key in ('Left', 'KP_4', 'KP_Left', 'KP_1', 'KP_7'):
            if p_hand:
                self.selected_idx = (self.selected_idx - 1) % len(p_hand)
                self.area.queue_draw()
            return True
        elif key in ('Right', 'KP_6', 'KP_Right', 'KP_3', 'KP_9'):
            if p_hand:
                self.selected_idx = (self.selected_idx + 1) % len(p_hand)
                self.area.queue_draw()
            return True

        # 4. CCP UP -> Send card or accept turn end (Pass / Done)
        if key in ('Up', 'KP_8', 'KP_Up', 'p', 'P', 'd', 'D'):
            self.do_up_action()
            return True

        # 5. CCP DOWN -> Accept incoming cards (Take)
        if key in ('Down', 'KP_2', 'KP_Down', 't', 'T'):
            self.do_take()
            return True

        return False

    def do_up_action(self):
        """UP action: sends selected card to table. If not playable, accepts turn end / passes."""
        if self.game.game_over:
            return
        played = self.play_selected_card()
        if not played:
            # If no card was played, try to pass / complete the bout
            self.do_pass()

    def on_click(self, widget, event):
        x, y = event.x, event.y
        log("Click at (%d, %d)" % (x, y))

        # 1. If Submenu Modal is open, handle its clicks
        if self.show_menu:
            # Submenu dialog box: x=360..920, y=120..600
            if 360 <= x <= 920 and 120 <= y <= 600:
                # Button 1: Resume (420..860, 260..316)
                if 420 <= x <= 860 and 260 <= y <= 316:
                    self.show_menu = False
                    self.area.queue_draw()
                    return True
                # Button 2: New Game (420..860, 326..382)
                elif 420 <= x <= 860 and 326 <= y <= 382:
                    self.new_game()
                    self.show_menu = False
                    return True
                # Button 3: Language Toggle (420..860, 392..448)
                elif 420 <= x <= 860 and 392 <= y <= 448:
                    self.toggle_lang()
                    return True
                # Button 4: Quit to Car (420..860, 458..514)
                elif 420 <= x <= 860 and 458 <= y <= 514:
                    self.quit()
                    return True
            else:
                # Tapping outside closes the modal
                self.show_menu = False
                self.area.queue_draw()
            return True

        # 2. Check Top Menu button: (590..690, 10..55)
        if 590 <= x <= 690 and 10 <= y <= 55:
            self.show_menu = True
            self.area.queue_draw()
            return True

        # 3. Big Action Buttons in Lower Corners
        # Big TAKE button in Bottom-Left Corner: (16..216, 520..695)
        if 16 <= x <= 216 and 520 <= y <= 695:
            self.do_take()
            return True

        # Big PASS / DONE button in Bottom-Right Corner: (1064..1264, 520..695)
        if 1064 <= x <= 1264 and 520 <= y <= 695:
            self.do_pass()
            return True

        # 4. Table arena tap: tapping center table sends selected card or passes
        if 220 <= x <= 1060 and 125 <= y < 475:
            self.do_up_action()
            return True

        # 5. Player's Hand Clicks (475 <= y <= 715)
        p_hand = self.game.hands[DurakGame.PLAYER]
        if p_hand and 475 <= y <= 715 and 220 <= x <= 1060:
            n = len(p_hand)
            hand_w = min(800, n * (HAND_CW + 18))
            start_x = 240 + (800 - hand_w) / 2
            spacing = (hand_w - HAND_CW) / max(1, n - 1) if n > 1 else 0

            # Scan right to left (topmost drawn card first)
            for i in range(n - 1, -1, -1):
                cx = start_x + i * spacing
                if cx <= x <= cx + HAND_CW:
                    if i == self.selected_idx:
                        self.play_selected_card()
                    else:
                        self.selected_idx = i
                        self.area.queue_draw()
                    return True

        return True

    def on_motion(self, widget, event):
        # Allow dragging across player hand to smoothly preview/select cards
        if not self.show_menu and (event.state & gtk.gdk.BUTTON1_MASK):
            x, y = event.x, event.y
            p_hand = self.game.hands[DurakGame.PLAYER]
            if p_hand and 475 <= y <= 715 and 220 <= x <= 1060:
                n = len(p_hand)
                hand_w = min(800, n * (HAND_CW + 18))
                start_x = 240 + (800 - hand_w) / 2
                spacing = (hand_w - HAND_CW) / max(1, n - 1) if n > 1 else 0
                for i in range(n - 1, -1, -1):
                    cx = start_x + i * spacing
                    if cx <= x <= cx + HAND_CW:
                        if i != self.selected_idx:
                            self.selected_idx = i
                            self.area.queue_draw()
                        break
        return True

    def on_release(self, widget, event):
        return True

    def play_selected_card(self):
        """Attempts to play the currently selected card. Returns True if played."""
        p_hand = self.game.hands[DurakGame.PLAYER]
        if not p_hand or self.selected_idx >= len(p_hand):
            return False

        card = p_hand[self.selected_idx]
        act_p = self.game.active_player()

        if act_p == DurakGame.PLAYER:
            if self.game.attacker == DurakGame.PLAYER:
                if self.game.can_attack(DurakGame.PLAYER, card):
                    self.game.attack(DurakGame.PLAYER, card)
                    if self.selected_idx >= len(self.game.hands[DurakGame.PLAYER]):
                        self.selected_idx = max(0, len(self.game.hands[DurakGame.PLAYER]) - 1)
                    self.after_player_move()
                    return True
            elif self.game.defender == DurakGame.PLAYER:
                if self.game.can_defend(DurakGame.PLAYER, card):
                    self.game.defend(DurakGame.PLAYER, card)
                    if self.selected_idx >= len(self.game.hands[DurakGame.PLAYER]):
                        self.selected_idx = max(0, len(self.game.hands[DurakGame.PLAYER]) - 1)
                    self.after_player_move()
                    return True
        return False

    def do_pass(self):
        if self.game.game_over:
            return
        if self.game.attacker == DurakGame.PLAYER:
            if self.game.defender_taking or len(self.game.undefended_pairs()) == 0:
                if self.game.pass_turn(DurakGame.PLAYER):
                    self.selected_idx = 0
                    self.after_player_move()

    def do_take(self):
        if self.game.game_over:
            return
        if self.game.defender == DurakGame.PLAYER and not self.game.defender_taking:
            if self.game.table:
                self.game.take(DurakGame.PLAYER)
                self.after_player_move()

    def new_game(self):
        self.game.start_game()
        self.selected_idx = 0
        self.show_menu = False
        self.after_player_move()

    def quit(self):
        if self.quitting:
            return
        self.quitting = True
        if getattr(self, 'kb_grabbed', False):
            try:
                gtk.gdk.keyboard_ungrab(gtk.get_current_event_time())
                self.kb_grabbed = False
            except Exception:
                pass
        if getattr(self, 'ptr_grabbed', False):
            try:
                gtk.gdk.pointer_ungrab(gtk.get_current_event_time())
                self.ptr_grabbed = False
            except Exception:
                pass
        self.save_stats()
        self.save_shot()
        self.write_result()
        if gtk is not None and gtk.main_level() > 0:
            gtk.main_quit()

    def save_shot(self):
        if not SHOTF or gtk is None:
            return
        try:
            root = gtk.gdk.get_default_root_window()
            w, h = root.get_size()
            pb = gtk.gdk.Pixbuf(gtk.gdk.COLORSPACE_RGB, False, 8, w, h)
            pb = pb.get_from_drawable(root, root.get_colormap(), 0, 0, 0, 0, w, h)
            pb.save(SHOTF, 'png')
            log("Screenshot saved to %s" % SHOTF)
        except Exception as e:
            log("Screenshot failed: %r" % (e,))

    def write_result(self):
        if not RESULTF:
            return
        try:
            f = open(RESULTF, 'w')
            for k, v in sorted(self.result.items()):
                f.write("%s=%s\n" % (k, v))
            f.close()
        except Exception:
            pass

    # ------------------------------------------------------------ Rendering
    def on_expose(self, widget, event):
        if cairo is None:
            return False
        cr = widget.window.cairo_create()
        try:
            if self.back is not None:
                self.render(self.backcr)
                cr.set_source_surface(self.back, 0, 0)
                cr.paint()
            else:
                self.render(cr)
        except Exception as e:
            log("Draw error: %r" % (e,))
        return False

    def _init_felt_surf(self):
        """Pre-renders casino felt background and central arena into RAM."""
        surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, self.W, self.H)
        cr = cairo.Context(surf)

        # 1. Background Felt Gradient
        pat = cairo.LinearGradient(0, 0, 0, self.H)
        pat.add_color_stop_rgb(0.0, 0.08, 0.22, 0.14)
        pat.add_color_stop_rgb(0.5, 0.05, 0.16, 0.10)
        pat.add_color_stop_rgb(1.0, 0.03, 0.11, 0.07)
        cr.set_source(pat)
        cr.rectangle(0, 0, self.W, self.H)
        cr.fill()

        # Outer gold trim border
        cr.set_source_rgba(0.9, 0.75, 0.35, 0.35)
        cr.set_line_width(2.5)
        rounded_rect(cr, 10, 10, self.W - 20, self.H - 20, 16)
        cr.stroke()

        # 2. Central Battle Arena felt backdrop
        rounded_rect(cr, 226, 122, 828, 346, 14)
        cr.set_source_rgba(0.01, 0.04, 0.02, 0.50)
        cr.fill()
        cr.set_source_rgba(0.2, 0.5, 0.3, 0.35)
        cr.set_line_width(1.5)
        cr.stroke()

        return surf

    def _create_card_blank(self, rw, rh):
        """Pre-renders shadow and ivory gradient body for card face."""
        surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(rw + 8), int(rh + 8))
        cr = cairo.Context(surf)
        # Shadow
        cr.save()
        cr.translate(3, 4)
        rounded_rect(cr, 0, 0, rw, rh, CARD_R)
        cr.set_source_rgba(0, 0, 0, 0.45)
        cr.fill()
        cr.restore()
        # Ivory body gradient
        rounded_rect(cr, 0, 0, rw, rh, CARD_R)
        body_pat = cairo.LinearGradient(0, 0, rw, rh)
        body_pat.add_color_stop_rgb(0.0, 0.99, 0.99, 0.98)
        body_pat.add_color_stop_rgb(1.0, 0.94, 0.94, 0.92)
        cr.set_source(body_pat)
        cr.fill()
        return surf

    def _create_card_back(self, w, h):
        """Pre-renders luxury geometric card back into an off-screen surface."""
        surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(w + 6), int(h + 6))
        cr = cairo.Context(surf)
        # Shadow
        cr.save()
        cr.translate(2, 3)
        rounded_rect(cr, 0, 0, w, h, CARD_R)
        cr.set_source_rgba(0, 0, 0, 0.45)
        cr.fill()
        cr.restore()

        # Base card
        rounded_rect(cr, 0, 0, w, h, CARD_R)
        cr.set_source_rgb(0.95, 0.95, 0.95)
        cr.fill_preserve()
        cr.set_source_rgb(0.4, 0.4, 0.4)
        cr.set_line_width(1.0)
        cr.stroke()

        # Inner decorative lattice field
        rounded_rect(cr, 4, 4, w - 8, h - 8, 4)
        pat = cairo.LinearGradient(0, 0, w, h)
        pat.add_color_stop_rgb(0.0, 0.12, 0.20, 0.42)
        pat.add_color_stop_rgb(1.0, 0.08, 0.12, 0.28)
        cr.set_source(pat)
        cr.fill_preserve()

        # Inner gold border
        cr.set_source_rgba(0.9, 0.75, 0.35, 0.7)
        cr.set_line_width(1.5)
        cr.stroke()

        # Center emblem
        draw_suit_path(cr, 'S', w / 2.0, h / 2.0, min(24, w * 0.35))
        return surf

    def render(self, cr):
        # 1. Background felt blit
        if self.felt_surf is not None:
            cr.set_source_surface(self.felt_surf, 0, 0)
            cr.paint()
        else:
            pat = cairo.LinearGradient(0, 0, 0, self.H)
            pat.add_color_stop_rgb(0.0, 0.08, 0.22, 0.14)
            pat.add_color_stop_rgb(0.5, 0.05, 0.16, 0.10)
            pat.add_color_stop_rgb(1.0, 0.03, 0.11, 0.07)
            cr.set_source(pat)
            cr.rectangle(0, 0, self.W, self.H)
            cr.fill()

        # 2. Top-Left: Opponent CPU Card Stack
        self.draw_cpu_stack(cr)

        # 3. Top-Right: Communal Deck & Large Trump Emblem
        self.draw_communal_deck(cr)

        # 4. Top-Center: Menu Button & Directional Battle Banner
        self.draw_battle_header(cr)

        # 5. Center Table Arena: Bouts (Attack & Defend cards)
        self.draw_table_bouts(cr)

        # 6. Bottom: Player's Hand (Much bigger cards)
        self.draw_player_hand(cr)

        # 7. Corners: Big TAKE and Big PASS / DONE Buttons
        self.draw_corner_action_buttons(cr)

        # 8. Modal Submenu Overlay (If open)
        if self.show_menu:
            self.draw_submenu_modal(cr)

    # ------------------------------------------------------------ UI Elements
    def draw_cpu_stack(self, cr):
        """Top-left: Opponent deck stack with prominent 'CPU 6x' indicator."""
        b_hand = self.game.hands[DurakGame.BOT]
        n = len(b_hand)

        # 3D Stacked deck of card backs
        sw, sh = 56, 78
        bx, by = 28, 20
        stack_count = min(3, max(1, n)) if n > 0 else 0
        for i in range(stack_count):
            self.draw_card_back(cr, bx + i * 5, by + i * 4, sw, sh)

        # Text Badge: "CPU 6x"
        cr.select_font_face('Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
        cr.set_font_size(17)
        cr.set_source_rgb(0.85, 0.85, 0.85)
        cr.move_to(bx + sw + 20, by + 30)
        cr.show_text(u_str(STRINGS[self.lang]['cpu_label']))

        # Large Count: e.g. "6x"
        cr.set_font_size(32)
        cr.set_source_rgb(1.0, 0.90, 0.35)
        cr.move_to(bx + sw + 20, by + 68)
        cr.show_text("%d\xc3\x97" % n)  # UTF-8 multiplication symbol ×

    def draw_communal_deck(self, cr):
        """Top-right: Draw deck with remaining count and large trump suit emblem."""
        deck_len = len(self.game.deck)
        trump = self.game.trump_card
        dx, dy = 1070, 20
        dw, dh = 56, 78

        # Draw Trump Card or placeholder
        if deck_len > 0:
            # Face-up trump card rotated horizontally underneath
            self.draw_card_face(cr, trump, dx + 12, dy + 6, dh, dw, horizontal=True)
            if deck_len > 1:
                # Face down deck stack on top
                for d in range(min(3, deck_len // 6)):
                    self.draw_card_back(cr, dx - d * 3, dy - d * 2, dw, dh)
        else:
            # Empty deck outline
            rounded_rect(cr, dx, dy, dw, dh, CARD_R)
            cr.set_source_rgba(0.4, 0.4, 0.4, 0.25)
            cr.fill()
            cr.set_source_rgba(0.9, 0.75, 0.35, 0.6)
            cr.set_dash([4.0, 4.0], 0)
            cr.stroke()
            cr.set_dash([], 0)

        # Remaining Count (Big bold number)
        cr.select_font_face('Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
        cr.set_font_size(30)
        cr.set_source_rgb(1.0, 1.0, 1.0)
        cr.move_to(dx + dw + 22, dy + 42)
        cr.show_text(str(deck_len))

        # Giant Trump Suit Symbol (No text name, pure clear icon)
        if trump.is_red():
            cr.set_source_rgb(0.90, 0.15, 0.15)
        else:
            cr.set_source_rgb(0.12, 0.14, 0.18)
        draw_suit_path(cr, self.game.trump_suit, dx + dw + 88, dy + 38, 44)

    def draw_battle_header(self, cr):
        """Top-Center: Menu button and directional tactical Attack/Defend banner."""
        cr.select_font_face('Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)

        # 1. Menu Button at Top Center: (600, 14, 80, 36)
        rounded_rect(cr, 600, 14, 80, 36, 8)
        cr.set_source_rgba(0.04, 0.10, 0.08, 0.85)
        cr.fill_preserve()
        cr.set_source_rgba(0.9, 0.75, 0.35, 0.6)
        cr.set_line_width(1.5)
        cr.stroke()

        cr.set_font_size(14)
        cr.set_source_rgb(1.0, 0.95, 0.85)
        lbl_m = u_str(STRINGS[self.lang]['menu_btn'])
        ext = cr.text_extents(lbl_m)
        cr.move_to(600 + (80 - ext[2]) / 2.0 - ext[0], 14 + (36 - ext[3]) / 2.0 - ext[1])
        cr.show_text(lbl_m)

        # 2. Directional Battle Indicator Banner (380, 58, 520, 52)
        bx, by, bw, bh = 380, 58, 520, 52
        rounded_rect(cr, bx, by, bw, bh, 10)

        if self.game.game_over:
            if self.game.winner == DurakGame.PLAYER:
                cr.set_source_rgba(0.10, 0.55, 0.20, 0.90)
                cr.fill_preserve()
                cr.set_source_rgb(0.4, 0.95, 0.4)
                banner_txt = u_str(STRINGS[self.lang]['game_win'])
            elif self.game.winner == DurakGame.BOT:
                cr.set_source_rgba(0.65, 0.12, 0.12, 0.90)
                cr.fill_preserve()
                cr.set_source_rgb(0.95, 0.4, 0.4)
                banner_txt = u_str(STRINGS[self.lang]['game_loss'])
            else:
                cr.set_source_rgba(0.45, 0.45, 0.10, 0.90)
                cr.fill_preserve()
                cr.set_source_rgb(0.95, 0.95, 0.4)
                banner_txt = u_str(STRINGS[self.lang]['game_draw'])
            cr.set_line_width(2.0)
            cr.stroke()
        else:
            is_player_atk = (self.game.attacker == DurakGame.PLAYER)
            if is_player_atk:
                # Green Attacking: pointing towards AI (UP ▲)
                cr.set_source_rgba(0.08, 0.45, 0.18, 0.90)
                cr.fill_preserve()
                cr.set_source_rgba(0.25, 0.85, 0.40, 0.95)
                cr.set_line_width(2.5)
                cr.stroke()
                cr.set_source_rgb(0.95, 1.0, 0.95)
                role_txt = u_str(STRINGS[self.lang]['attacking'])
                banner_txt = "\xe2\x96\xb2  %s  \xe2\x96\xb2" % role_txt  # ▲ ATTACKING ▲
            else:
                # Red Defending: pointing towards Player (DOWN ▼)
                cr.set_source_rgba(0.60, 0.12, 0.12, 0.90)
                cr.fill_preserve()
                cr.set_source_rgba(0.95, 0.30, 0.30, 0.95)
                cr.set_line_width(2.5)
                cr.stroke()
                cr.set_source_rgb(1.0, 0.95, 0.95)
                if self.game.defender_taking:
                    role_txt = u_str(STRINGS[self.lang]['taking'])
                else:
                    role_txt = u_str(STRINGS[self.lang]['defending'])
                banner_txt = "\xe2\x96\xbc  %s  \xe2\x96\xbc" % role_txt  # ▼ DEFENDING ▼

        cr.set_font_size(20)
        ext = cr.text_extents(banner_txt)
        cr.move_to(bx + (bw - ext[2]) / 2.0 - ext[0], by + (bh - ext[3]) / 2.0 - ext[1])
        cr.show_text(banner_txt)

    def draw_table_bouts(self, cr):
        """Draws center bouts with bigger cards."""
        table = self.game.table
        col_w = 138
        start_x = 240

        if not table:
            cr.select_font_face('Sans', cairo.FONT_SLANT_ITALIC, cairo.FONT_WEIGHT_NORMAL)
            cr.set_font_size(20)
            cr.set_source_rgba(0.7, 0.85, 0.75, 0.55)
            is_player_atk = (self.game.attacker == DurakGame.PLAYER)
            msg = STRINGS[self.lang]['table_ready'] if is_player_atk else STRINGS[self.lang]['waiting_bot']
            ext = cr.text_extents(u_str(msg))
            cr.move_to(240 + (800 - ext[2]) / 2.0 - ext[0], 285)
            cr.show_text(u_str(msg))
            return

        for idx, pair in enumerate(table):
            atk_card, def_card = pair
            col_x = start_x + idx * col_w

            # Attack card (Top of bout)
            self.draw_card_face(cr, atk_card, col_x, 145, TABLE_CW, TABLE_CH)

            # Defense card (Bottom/overlapping of bout)
            if def_card is not None:
                self.draw_card_face(cr, def_card, col_x + 18, 215, TABLE_CW, TABLE_CH)
            else:
                # Slot for defense card
                rounded_rect(cr, col_x + 18, 215, TABLE_CW, TABLE_CH, CARD_R)
                cr.set_source_rgba(0.10, 0.15, 0.12, 0.65)
                cr.fill()
                cr.set_source_rgba(0.9, 0.7, 0.2, 0.8)
                cr.set_line_width(2.0)
                cr.set_dash([5.0, 4.0], 0)
                cr.stroke()
                cr.set_dash([], 0)

                cr.select_font_face('Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
                cr.set_font_size(15)
                cr.set_source_rgb(0.9, 0.75, 0.3)
                lbl = u_str(STRINGS[self.lang]['defending'])
                ext = cr.text_extents(lbl)
                cr.move_to(col_x + 18 + (TABLE_CW - ext[2]) / 2.0 - ext[0], 215 + TABLE_CH / 2.0)
                cr.show_text(lbl)

    def draw_player_hand(self, cr):
        """Draws player hand cards (Much bigger, prominent, driver-seat readable)."""
        p_hand = self.game.hands[DurakGame.PLAYER]
        n = len(p_hand)
        if n == 0:
            return

        hand_w = min(800, n * (HAND_CW + 18))
        start_x = 240 + (800 - hand_w) / 2
        spacing = (hand_w - HAND_CW) / max(1, n - 1) if n > 1 else 0

        act_p = self.game.active_player()
        is_my_turn = (act_p == DurakGame.PLAYER)

        for i, card in enumerate(p_hand):
            cx = start_x + i * spacing
            selected = (i == self.selected_idx)
            cy = 515 - (26 if selected else 0)

            playable = False
            if is_my_turn:
                if self.game.attacker == DurakGame.PLAYER:
                    playable = self.game.can_attack(DurakGame.PLAYER, card)
                elif self.game.defender == DurakGame.PLAYER:
                    playable = self.game.can_defend(DurakGame.PLAYER, card)

            is_trump = (card.suit == self.game.trump_suit)
            self.draw_card_face(
                cr, card, cx, cy, HAND_CW, HAND_CH,
                selected=selected, playable=playable, is_trump=is_trump
            )

    def draw_corner_action_buttons(self, cr):
        """Draws big TAKE and big PASS/DONE touch buttons in opposite lower corners."""
        cr.select_font_face('Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)

        # 1. Big TAKE CARDS button (Bottom-Left: 16, 520, 200, 175)
        can_take = False
        if not self.game.game_over and (self.game.defender == DurakGame.PLAYER) and not self.game.defender_taking:
            if self.game.table:
                can_take = True

        rounded_rect(cr, 16, 520, 200, 175, 14)
        if can_take:
            cr.set_source_rgba(0.85, 0.35, 0.12, 0.95)
        else:
            cr.set_source_rgba(0.24, 0.18, 0.15, 0.55)
        cr.fill_preserve()
        cr.set_source_rgb(0.95, 0.95, 0.95) if can_take else cr.set_source_rgba(0.7, 0.7, 0.7, 0.3)
        cr.set_line_width(2.5 if can_take else 1.0)
        cr.stroke()

        # TAKE Main Label (26pt)
        lbl_take = u_str(STRINGS[self.lang]['take_cards'])
        cr.set_font_size(24 if self.lang == 'ru' else 26)
        cr.set_source_rgb(1.0, 1.0, 1.0) if can_take else cr.set_source_rgba(1, 1, 1, 0.4)
        ext = cr.text_extents(lbl_take)
        cr.move_to(16 + (200 - ext[2]) / 2.0 - ext[0], 520 + 80)
        cr.show_text(lbl_take)

        # Subtitle ("Pick Up (DOWN)")
        lbl_tsub = u_str(STRINGS[self.lang]['take_sub'])
        cr.set_font_size(14)
        cr.set_source_rgb(1.0, 0.9, 0.8) if can_take else cr.set_source_rgba(0.8, 0.8, 0.8, 0.3)
        ext2 = cr.text_extents(lbl_tsub)
        cr.move_to(16 + (200 - ext2[2]) / 2.0 - ext2[0], 520 + 120)
        cr.show_text(lbl_tsub)

        # 2. Big PASS / DONE button (Bottom-Right: 1064, 520, 200, 175)
        can_pass = False
        if not self.game.game_over and (self.game.attacker == DurakGame.PLAYER):
            if self.game.defender_taking or (self.game.table and len(self.game.undefended_pairs()) == 0):
                can_pass = True

        rounded_rect(cr, 1064, 520, 200, 175, 14)
        if can_pass:
            cr.set_source_rgba(0.12, 0.65, 0.25, 0.95)
        else:
            cr.set_source_rgba(0.15, 0.25, 0.18, 0.55)
        cr.fill_preserve()
        cr.set_source_rgb(0.95, 0.95, 0.95) if can_pass else cr.set_source_rgba(0.7, 0.7, 0.7, 0.3)
        cr.set_line_width(2.5 if can_pass else 1.0)
        cr.stroke()

        # PASS Main Label (26pt)
        lbl_pass = u_str(STRINGS[self.lang]['pass_done'])
        cr.set_font_size(22 if self.lang == 'ru' else 24)
        cr.set_source_rgb(1.0, 1.0, 1.0) if can_pass else cr.set_source_rgba(1, 1, 1, 0.4)
        ext = cr.text_extents(lbl_pass)
        cr.move_to(1064 + (200 - ext[2]) / 2.0 - ext[0], 520 + 80)
        cr.show_text(lbl_pass)

        # Subtitle ("End Turn (UP)")
        lbl_psub = u_str(STRINGS[self.lang]['pass_sub'])
        cr.set_font_size(14)
        cr.set_source_rgb(0.9, 1.0, 0.9) if can_pass else cr.set_source_rgba(0.8, 0.8, 0.8, 0.3)
        ext2 = cr.text_extents(lbl_psub)
        cr.move_to(1064 + (200 - ext2[2]) / 2.0 - ext2[0], 520 + 120)
        cr.show_text(lbl_psub)

    def draw_submenu_modal(self, cr):
        """Draws modal pause dialog with record, new game, language toggle, and quit."""
        # 1. Dim background
        cr.set_source_rgba(0.0, 0.0, 0.0, 0.82)
        cr.rectangle(0, 0, self.W, self.H)
        cr.fill()

        # 2. Centered Modal Box (x=360, y=110, w=560, h=500)
        mx, my, mw, mh = 360, 110, 560, 500
        rounded_rect(cr, mx, my, mw, mh, 16)
        cr.set_source_rgba(0.05, 0.12, 0.08, 0.98)
        cr.fill_preserve()
        cr.set_source_rgba(0.9, 0.75, 0.35, 0.85)
        cr.set_line_width(2.5)
        cr.stroke()

        # Title
        cr.select_font_face('Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
        cr.set_font_size(24)
        cr.set_source_rgb(1.0, 0.85, 0.35)
        lbl_title = u_str(STRINGS[self.lang]['menu_title'])
        ext = cr.text_extents(lbl_title)
        cr.move_to(mx + (mw - ext[2]) / 2.0 - ext[0], my + 44)
        cr.show_text(lbl_title)

        # Player Record Pill
        rounded_rect(cr, mx + 40, my + 65, mw - 80, 68, 10)
        cr.set_source_rgba(0.02, 0.05, 0.03, 0.75)
        cr.fill_preserve()
        cr.set_source_rgba(0.9, 0.75, 0.35, 0.4)
        cr.set_line_width(1.0)
        cr.stroke()

        total = self.stats['wins'] + self.stats['losses'] + self.stats['draws']
        rate = int(round((self.stats['wins'] * 100.0) / total)) if total > 0 else 0

        cr.set_font_size(15)
        cr.set_source_rgb(0.9, 0.75, 0.35)
        lbl_rec = u_str(STRINGS[self.lang]['record'])
        ext = cr.text_extents(lbl_rec)
        cr.move_to(mx + (mw - ext[2]) / 2.0 - ext[0], my + 88)
        cr.show_text(lbl_rec)

        cr.set_font_size(17)
        cr.set_source_rgb(0.95, 0.95, 0.95)
        stat_line = "%s   |   %s   |   %s" % (
            STRINGS[self.lang]['wins'] % self.stats['wins'],
            STRINGS[self.lang]['losses'] % self.stats['losses'],
            STRINGS[self.lang]['win_rate'] % rate
        )
        ext = cr.text_extents(u_str(stat_line))
        cr.move_to(mx + (mw - ext[2]) / 2.0 - ext[0], my + 118)
        cr.show_text(u_str(stat_line))

        # Modal Buttons (each 440 x 56, centered)
        btn_x = mx + 60
        btn_w = mw - 120
        btn_h = 56

        # Button 1: Resume Game (y=260)
        rounded_rect(cr, btn_x, my + 155, btn_w, btn_h, 10)
        cr.set_source_rgba(0.12, 0.50, 0.22, 0.90)
        cr.fill_preserve()
        cr.set_source_rgba(0.4, 0.9, 0.5, 0.8)
        cr.set_line_width(2.0)
        cr.stroke()
        cr.set_font_size(19)
        cr.set_source_rgb(1.0, 1.0, 1.0)
        lbl_res = u_str(STRINGS[self.lang]['resume'])
        ext = cr.text_extents(lbl_res)
        cr.move_to(btn_x + (btn_w - ext[2]) / 2.0 - ext[0], my + 155 + (btn_h - ext[3]) / 2.0 - ext[1])
        cr.show_text(lbl_res)

        # Button 2: New Game (y=325)
        rounded_rect(cr, btn_x, my + 225, btn_w, btn_h, 10)
        cr.set_source_rgba(0.18, 0.35, 0.65, 0.90)
        cr.fill_preserve()
        cr.set_source_rgba(0.4, 0.65, 0.95, 0.8)
        cr.set_line_width(2.0)
        cr.stroke()
        cr.set_font_size(19)
        cr.set_source_rgb(1.0, 1.0, 1.0)
        lbl_ng = u_str(STRINGS[self.lang]['new_game'])
        ext = cr.text_extents(lbl_ng)
        cr.move_to(btn_x + (btn_w - ext[2]) / 2.0 - ext[0], my + 225 + (btn_h - ext[3]) / 2.0 - ext[1])
        cr.show_text(lbl_ng)

        # Button 3: Language Toggle (y=395)
        rounded_rect(cr, btn_x, my + 295, btn_w, btn_h, 10)
        cr.set_source_rgba(0.25, 0.25, 0.35, 0.90)
        cr.fill_preserve()
        cr.set_source_rgba(0.7, 0.7, 0.85, 0.8)
        cr.set_line_width(2.0)
        cr.stroke()
        cr.set_font_size(18)
        cr.set_source_rgb(1.0, 1.0, 1.0)
        lbl_lg = u_str(STRINGS[self.lang]['lang_label'])
        ext = cr.text_extents(lbl_lg)
        cr.move_to(btn_x + (btn_w - ext[2]) / 2.0 - ext[0], my + 295 + (btn_h - ext[3]) / 2.0 - ext[1])
        cr.show_text(lbl_lg)

        # Button 4: Quit to Car (y=465)
        rounded_rect(cr, btn_x, my + 365, btn_w, btn_h, 10)
        cr.set_source_rgba(0.65, 0.15, 0.15, 0.90)
        cr.fill_preserve()
        cr.set_source_rgba(0.95, 0.4, 0.4, 0.8)
        cr.set_line_width(2.0)
        cr.stroke()
        cr.set_font_size(19)
        cr.set_source_rgb(1.0, 1.0, 1.0)
        lbl_qt = u_str(STRINGS[self.lang]['quit'])
        ext = cr.text_extents(lbl_qt)
        cr.move_to(btn_x + (btn_w - ext[2]) / 2.0 - ext[0], my + 365 + (btn_h - ext[3]) / 2.0 - ext[1])
        cr.show_text(lbl_qt)

    # ------------------------------------------------------------ Card Face / Back Art
    def draw_card_face(self, cr, card, x, y, w, h, selected=False, playable=False, is_trump=False, horizontal=False):
        """Renders crisp vector card face with cached blanks."""
        cr.save()
        if horizontal:
            cr.translate(x + h, y)
            cr.rotate(math.pi / 2)
            rw, rh = h, w
        else:
            cr.translate(x, y)
            rw, rh = w, h

        # Pre-rendered blank (shadow + ivory base gradient)
        key = (int(rw), int(rh))
        blank = self.card_blanks.get(key)
        if blank is None and cairo is not None:
            blank = self._create_card_blank(rw, rh)
            self.card_blanks[key] = blank

        if blank is not None:
            cr.set_source_surface(blank, 0, 0)
            cr.paint()
        else:
            cr.save()
            cr.translate(3, 4)
            rounded_rect(cr, 0, 0, rw, rh, CARD_R)
            cr.set_source_rgba(0, 0, 0, 0.45)
            cr.fill()
            cr.restore()
            rounded_rect(cr, 0, 0, rw, rh, CARD_R)
            body_pat = cairo.LinearGradient(0, 0, rw, rh)
            body_pat.add_color_stop_rgb(0.0, 0.99, 0.99, 0.98)
            body_pat.add_color_stop_rgb(1.0, 0.94, 0.94, 0.92)
            cr.set_source(body_pat)
            cr.fill_preserve()

        # Card border
        rounded_rect(cr, 0, 0, rw, rh, CARD_R)
        if selected:
            cr.set_source_rgb(0.98, 0.82, 0.25)
            cr.set_line_width(4.0)
        elif is_trump:
            cr.set_source_rgb(0.85, 0.65, 0.20)
            cr.set_line_width(3.0)
        elif playable:
            cr.set_source_rgb(0.3, 0.7, 0.9)
            cr.set_line_width(2.5)
        else:
            cr.set_source_rgb(0.3, 0.32, 0.35)
            cr.set_line_width(1.0)
        cr.stroke()

        # Ink color
        if card.is_red():
            cr.set_source_rgb(0.85, 0.12, 0.12)
        else:
            cr.set_source_rgb(0.10, 0.12, 0.15)

        # Corner Rank & Suit (Top-Left)
        cr.select_font_face('Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
        disp_rank = u_str(card.rank_display(self.lang))
        corner_font = 24 if rw >= 100 else 18
        cr.set_font_size(corner_font if len(card.rank) == 1 else corner_font - 3)
        cr.move_to(8, corner_font + 4)
        cr.show_text(disp_rank)
        draw_suit_path(cr, card.suit, 18, corner_font + 20, 16 if rw >= 100 else 13)

        # Center Suit Art (Prominent)
        center_suit_size = 44 if rw >= 100 else 34
        draw_suit_path(cr, card.suit, rw / 2.0, rh / 2.0, center_suit_size)

        # Bottom-Right Corner (Inverted)
        cr.save()
        cr.translate(rw, rh)
        cr.rotate(math.pi)
        cr.move_to(8, corner_font + 4)
        cr.show_text(disp_rank)
        draw_suit_path(cr, card.suit, 18, corner_font + 20, 16 if rw >= 100 else 13)
        cr.restore()

        cr.restore()

    def draw_card_back(self, cr, x, y, w, h):
        """Renders luxury geometric card back from cache."""
        key = (int(w), int(h))
        surf = self.card_backs.get(key)
        if surf is None and cairo is not None:
            surf = self._create_card_back(w, h)
            self.card_backs[key] = surf

        if surf is not None:
            cr.set_source_surface(surf, x, y)
            cr.paint()
        else:
            cr.save()
            cr.translate(x, y)
            rounded_rect(cr, 0, 0, w, h, CARD_R)
            cr.set_source_rgb(0.95, 0.95, 0.95)
            cr.fill_preserve()
            cr.set_source_rgb(0.4, 0.4, 0.4)
            cr.set_line_width(1.0)
            cr.stroke()
            rounded_rect(cr, 4, 4, w - 8, h - 8, 4)
            cr.set_source_rgb(0.12, 0.20, 0.42)
            cr.fill()
            cr.restore()


# ---------------------------------------------------------------- Main Entry Point
def main():
    if gtk is None or cairo is None:
        print("ERROR: PyGTK and Cairo are required to run Durak graphical UI.")
        sys.exit(1)

    app = DurakApp()
    gtk.main()


if __name__ == '__main__':
    main()
