# -*- coding: utf-8 -*-
"""Durak Card Game Engine (Python 2.6+ / 3.x compatible).

Implements classic Russian Podkidnoy Durak ("Подкидной дурак"):
- 36 card deck (ranks 6..14: 6, 7, 8, 9, 10, J, Q, K, A; 4 suits).
- Trump card revealed from bottom of deck.
- 6-card hand replenishment (attacker first, then defender).
- Attack with any card when table is empty, or matching ranks when table has cards.
- Defender beats same-suit with higher rank, or non-trump with trump, or trump with higher trump.
- Discard (Bito) when all attacks defended and attacker passes.
- Take (Vzyal) when defender cannot or chooses not to defend.
- Heuristic Bot AI for attacking and defending.
"""
import random
import sys

SUITS = ('S', 'H', 'D', 'C')  # Spades, Hearts, Diamonds, Clubs
SUIT_NAMES = {'S': 'Spades', 'H': 'Hearts', 'D': 'Diamonds', 'C': 'Clubs'}
SUIT_SYMBOLS = {'S': u'\u2660', 'H': u'\u2665', 'D': u'\u2666', 'C': u'\u2663'}
SUIT_COLORS = {'S': 'black', 'H': 'red', 'D': 'red', 'C': 'black'}

RANK_VALUES = {
    '6': 6, '7': 7, '8': 8, '9': 9, '10': 10,
    'J': 11, 'Q': 12, 'K': 13, 'A': 14
}
VALUE_RANKS = dict((v, k) for k, v in RANK_VALUES.items())
RANKS_ORDER = ('6', '7', '8', '9', '10', 'J', 'Q', 'K', 'A')


class Card(object):
    """A playing card with rank ('6'..'A') and suit ('S','H','D','C')."""

    def __init__(self, rank, suit):
        if rank not in RANK_VALUES:
            raise ValueError("Invalid rank: %r" % (rank,))
        if suit not in SUITS:
            raise ValueError("Invalid suit: %r" % (suit,))
        self.rank = rank
        self.suit = suit
        self.value = RANK_VALUES[rank]

    def __repr__(self):
        return "%s%s" % (self.rank, self.suit)

    def to_str(self):
        return "%s%s" % (self.rank, self.suit)

    def rank_display(self, lang='en'):
        if lang == 'ru':
            ru_map = {'J': u'\u0412', 'Q': u'\u0414', 'K': u'\u041a', 'A': u'\u0422'}
            return ru_map.get(self.rank, unicode(self.rank) if sys.version_info[0] < 3 else self.rank)
        return unicode(self.rank) if sys.version_info[0] < 3 else self.rank

    def symbol_str(self):
        sym = SUIT_SYMBOLS.get(self.suit, self.suit)
        return u"%s%s" % (self.rank, sym)

    def is_red(self):
        return self.suit in ('H', 'D')

    def __eq__(self, other):
        if not isinstance(other, Card):
            return False
        return self.rank == other.rank and self.suit == other.suit

    def __ne__(self, other):
        return not self.__eq__(other)

    def __hash__(self):
        return hash((self.rank, self.suit))

    def beats(self, other, trump_suit):
        """Returns True if self beats other given the trump suit."""
        if not isinstance(other, Card):
            return False
        if self.suit == other.suit:
            return self.value > other.value
        if self.suit == trump_suit and other.suit != trump_suit:
            return True
        return False


def make_deck():
    """Returns a shuffled 36-card deck."""
    cards = []
    for s in SUITS:
        for r in RANKS_ORDER:
            cards.append(Card(r, s))
    random.shuffle(cards)
    return cards


class DurakGame(object):
    """State machine for a two-player Durak match."""

    PLAYER = 0
    BOT = 1

    def __init__(self, seed=None):
        if seed is not None:
            random.seed(seed)
        self.deck = []
        self.trump_card = None
        self.trump_suit = None
        self.discard_pile = []
        self.hands = {self.PLAYER: [], self.BOT: []}
        self.attacker = self.PLAYER
        self.defender = self.BOT
        # table is list of [attack_card, defense_card_or_None]
        self.table = []
        self.defender_taking = False
        self.game_over = False
        self.winner = None  # 0 (PLAYER), 1 (BOT), or -1 (Draw)
        self.bout_count = 0
        self.status_key = 'new_game'
        self.status_args = ()
        self.status_msg = "New Game"
        self.start_game()

    def set_status(self, key, *args):
        self.status_key = key
        self.status_args = args
        self.status_msg = self.format_status('en')

    def format_status(self, lang='en'):
        k = self.status_key
        a = self.status_args

        def c_str(card):
            if isinstance(card, Card):
                r = card.rank_display(lang)
                sym = SUIT_SYMBOLS.get(card.suit, card.suit)
                return u"%s%s" % (r, sym)
            return unicode(card) if sys.version_info[0] < 3 else str(card)

        if lang == 'ru':
            if k == 'new_game':
                return u"Новая игра. Удачи!"
            elif k == 'lowest_trump_p':
                return u"У вас младший козырь (%s). Ваш ход!" % c_str(a[0])
            elif k == 'lowest_trump_b':
                return u"У бота младший козырь (%s). Бот атакует!" % c_str(a[0])
            elif k == 'no_trumps':
                return u"Козырей на руках нет. Вы ходите первым!"
            elif k == 'attacked':
                who = u"Вы" if a[0] == self.PLAYER else u"Бот"
                return u"%s: ход картой %s." % (who, c_str(a[1]))
            elif k == 'defended':
                who = u"Вы" if a[0] == self.PLAYER else u"Бот"
                return u"%s: отбито %s картой %s." % (who, c_str(a[1]), c_str(a[2]))
            elif k == 'take_declared':
                who = u"Вы" if a[0] == self.PLAYER else u"Бот"
                return u"%s: беру карты. Можно подкинуть еще." % who
            elif k == 'bito':
                who = u"Ваш" if a[0] == self.PLAYER else u"Бота"
                return u"Бито! Чистый стол. %s ход." % who
            elif k == 'taken':
                who = u"Вы" if a[0] == self.PLAYER else u"Бот"
                return u"Карты взяты. %s ходит снова." % who
            elif k == 'win_player':
                return u"ВЫ ПОБЕДИЛИ! Бот остался в Дураках!"
            elif k == 'win_bot':
                return u"БОТ ПОБЕДИЛ! Вы остались в Дураках!"
            elif k == 'win_draw':
                return u"Ничья! Карты закончились у обоих игроков."
        else:
            if k == 'new_game':
                return u"New Game. Good luck!"
            elif k == 'lowest_trump_p':
                return u"You have lowest trump (%s). Your turn to attack!" % c_str(a[0])
            elif k == 'lowest_trump_b':
                return u"Bot has lowest trump (%s). Bot attacks!" % c_str(a[0])
            elif k == 'no_trumps':
                return u"No trumps held. You attack first!"
            elif k == 'attacked':
                who = u"You" if a[0] == self.PLAYER else u"Bot"
                return u"%s attacked with %s." % (who, c_str(a[1]))
            elif k == 'defended':
                who = u"You" if a[0] == self.PLAYER else u"Bot"
                return u"%s defended %s with %s." % (who, c_str(a[1]), c_str(a[2]))
            elif k == 'take_declared':
                who = u"You" if a[0] == self.PLAYER else u"Bot"
                return u"%s gave up and will take cards. Attacker may toss more." % who
            elif k == 'bito':
                who = u"Your" if a[0] == self.PLAYER else u"Bot's"
                return u"Bout cleared (Bito)! %s turn to attack." % who
            elif k == 'taken':
                who = u"You" if a[0] == self.PLAYER else u"Bot"
                return u"Cards taken! %s attacks again." % who
            elif k == 'win_player':
                return u"YOU WIN! Bot is the Durak!"
            elif k == 'win_bot':
                return u"BOT WINS! You are the Durak!"
            elif k == 'win_draw':
                return u"Game Draw! Both players ran out of cards."

        return self.status_msg

    def start_game(self):
        """Deal new game: 6 cards each, trump card revealed at deck bottom."""
        self.deck = make_deck()
        self.discard_pile = []
        self.table = []
        self.defender_taking = False
        self.game_over = False
        self.winner = None
        self.bout_count = 1

        # Reveal trump card (bottom of deck)
        self.trump_card = self.deck[0]
        self.trump_suit = self.trump_card.suit

        # Deal 6 cards to each player
        self.hands[self.PLAYER] = []
        self.hands[self.BOT] = []
        for _ in range(6):
            if self.deck:
                self.hands[self.PLAYER].append(self.deck.pop())
            if self.deck:
                self.hands[self.BOT].append(self.deck.pop())

        self.sort_hand(self.PLAYER)
        self.sort_hand(self.BOT)

        # First attacker: player holding lowest trump card
        p_trumps = [c for c in self.hands[self.PLAYER] if c.suit == self.trump_suit]
        b_trumps = [c for c in self.hands[self.BOT] if c.suit == self.trump_suit]
        p_min = min([c.value for c in p_trumps]) if p_trumps else 999
        b_min = min([c.value for c in b_trumps]) if b_trumps else 999

        if p_min < b_min:
            self.attacker = self.PLAYER
            self.defender = self.BOT
            self.set_status('lowest_trump_p', min(p_trumps, key=lambda c: c.value))
        elif b_min < p_min:
            self.attacker = self.BOT
            self.defender = self.PLAYER
            self.set_status('lowest_trump_b', min(b_trumps, key=lambda c: c.value))
        else:
            self.attacker = self.PLAYER
            self.defender = self.BOT
            self.set_status('no_trumps')

    def sort_hand(self, player_id):
        """Sort cards: non-trumps by suit then rank, trumps last by rank."""
        suit_order = {'S': 0, 'C': 1, 'D': 2, 'H': 3}
        trump = self.trump_suit

        def sort_key(c):
            is_trump = 1 if c.suit == trump else 0
            return (is_trump, suit_order.get(c.suit, 0), c.value)

        self.hands[player_id].sort(key=sort_key)

    def active_player(self):
        """Returns which player needs to act right now: self.attacker or self.defender."""
        if self.game_over:
            return None
        if len(self.table) == 0:
            return self.attacker
        if self.defender_taking:
            return self.attacker
        if len(self.undefended_pairs()) > 0:
            return self.defender
        return self.attacker

    def ranks_on_table(self):
        """Set of all card ranks currently on the table (attack and defense)."""
        ranks = set()
        for pair in self.table:
            if pair[0] is not None:
                ranks.add(pair[0].rank)
            if pair[1] is not None:
                ranks.add(pair[1].rank)
        return ranks

    def undefended_pairs(self):
        """List of (index, attack_card) for all currently undefended bouts."""
        return [(i, pair[0]) for i, pair in enumerate(self.table) if pair[1] is None]

    def can_attack(self, player_id, card):
        """Check if player can legally play card as an attack."""
        if self.game_over:
            return False
        if player_id != self.attacker:
            return False
        if card not in self.hands[player_id]:
            return False

        # Bout limit: maximum 6 attack cards
        if len(self.table) >= 6:
            return False

        # Cannot attack with more cards than defender can defend / hold
        # In durak, max attack cards in a bout cannot exceed defender hand + already undefended
        total_attacks = len(self.table)
        defender_hand_size = len(self.hands[self.defender])
        undefended = len(self.undefended_pairs())
        if not self.defender_taking and undefended >= defender_hand_size:
            return False

        if len(self.table) == 0:
            return True

        # Matching rank rule
        return card.rank in self.ranks_on_table()

    def attack(self, player_id, card):
        """Play card as an attack."""
        if not self.can_attack(player_id, card):
            return False
        self.hands[player_id].remove(card)
        self.table.append([card, None])
        self.set_status('attacked', player_id, card)
        return True

    def can_defend(self, player_id, defense_card, attack_card=None):
        """Check if defense_card can beat attack_card."""
        if self.game_over:
            return False
        if player_id != self.defender:
            return False
        if self.defender_taking:
            return False
        if defense_card not in self.hands[player_id]:
            return False

        undefended = self.undefended_pairs()
        if not undefended:
            return False

        if attack_card is not None:
            return defense_card.beats(attack_card, self.trump_suit)

        # Any undefended attack card it can beat?
        for _, atk in undefended:
            if defense_card.beats(atk, self.trump_suit):
                return True
        return False

    def defend(self, player_id, defense_card, pair_index=None):
        """Play defense_card to beat an attack card."""
        if self.game_over or player_id != self.defender or self.defender_taking:
            return False
        if defense_card not in self.hands[player_id]:
            return False

        undefended = self.undefended_pairs()
        if not undefended:
            return False

        target_idx = None
        if pair_index is not None:
            if pair_index < len(self.table) and self.table[pair_index][1] is None:
                if defense_card.beats(self.table[pair_index][0], self.trump_suit):
                    target_idx = pair_index
        else:
            for idx, atk in undefended:
                if defense_card.beats(atk, self.trump_suit):
                    target_idx = idx
                    break

        if target_idx is None:
            return False

        self.hands[player_id].remove(defense_card)
        atk_card = self.table[target_idx][0]
        self.table[target_idx][1] = defense_card
        self.set_status('defended', player_id, atk_card, defense_card)
        return True

    def take(self, player_id):
        """Defender gives up and accepts cards."""
        if self.game_over or player_id != self.defender or self.defender_taking:
            return False
        if not self.table:
            return False
        self.defender_taking = True
        self.set_status('take_declared', player_id)
        return True

    def pass_turn(self, player_id):
        """Attacker finishes turn.
        
        If defender is taking, concludes take.
        If all cards on table are defended, moves cards to discard pile (Bito).
        """
        if self.game_over or player_id != self.attacker:
            return False
        if not self.table:
            return False

        if self.defender_taking:
            self._conclude_take()
            return True

        undefended = self.undefended_pairs()
        if undefended:
            # Cannot pass while attacks are still undefended unless defender takes
            return False

        # All defended: Bout won by defender! Discard all cards on table (Bito)
        self._conclude_bito()
        return True

    def _conclude_bito(self):
        """Bout successfully defended and attacker passed: discard pile and switch roles."""
        for pair in self.table:
            if pair[0]:
                self.discard_pile.append(pair[0])
            if pair[1]:
                self.discard_pile.append(pair[1])
        self.table = []
        self.defender_taking = False
        self.bout_count += 1

        # Refill hands: attacker draws first, then defender
        self._refill_hands()

        # Check win/loss
        if self._check_game_over():
            return

        # Defender becomes the new attacker
        prev_def = self.defender
        self.defender = self.attacker
        self.attacker = prev_def

        self.set_status('bito', self.attacker)

    def _conclude_take(self):
        """Defender takes all table cards. Attacker attacks again next bout."""
        table_cards = []
        for pair in self.table:
            if pair[0]:
                table_cards.append(pair[0])
            if pair[1]:
                table_cards.append(pair[1])
        self.hands[self.defender].extend(table_cards)
        self.sort_hand(self.defender)
        self.table = []
        self.defender_taking = False
        self.bout_count += 1

        # Attacker refills hand up to 6 cards (defender took cards so doesn't draw)
        self._refill_single(self.attacker)
        self.sort_hand(self.attacker)

        # Check win/loss
        if self._check_game_over():
            return

        # Attacker attacks AGAIN
        self.set_status('taken', self.attacker)

    def _refill_hands(self):
        """Refill hands to 6 cards: attacker draws first, defender second."""
        self._refill_single(self.attacker)
        self._refill_single(self.defender)
        self.sort_hand(self.PLAYER)
        self.sort_hand(self.BOT)

    def _refill_single(self, player_id):
        while len(self.hands[player_id]) < 6 and self.deck:
            self.hands[player_id].append(self.deck.pop())

    def _check_game_over(self):
        """Check if game has ended (deck empty and someone ran out of cards)."""
        if len(self.deck) > 0:
            return False

        p_empty = len(self.hands[self.PLAYER]) == 0
        b_empty = len(self.hands[self.BOT]) == 0

        if p_empty and b_empty:
            self.game_over = True
            self.winner = -1
            self.set_status('win_draw')
            return True
        elif p_empty:
            self.game_over = True
            self.winner = self.PLAYER
            self.set_status('win_player')
            return True
        elif b_empty:
            self.game_over = True
            self.winner = self.BOT
            self.set_status('win_bot')
            return True

        return False


class DurakAI(object):
    """Heuristic Bot AI for playing Durak."""

    def __init__(self, bot_id=DurakGame.BOT):
        self.bot_id = bot_id

    def decide_move(self, game):
        """Returns action tuple:
        ('attack', card), ('defend', card, pair_idx), ('take', None), ('pass', None), or ('wait', None)
        """
        if game.game_over:
            return ('wait', None)

        cur_active = game.active_player()
        if cur_active != self.bot_id:
            return ('wait', None)

        if self.bot_id == game.attacker:
            return self._decide_attack(game)
        else:
            return self._decide_defense(game)

    def _decide_attack(self, game):
        hand = list(game.hands[self.bot_id])
        if not hand:
            return ('pass', None)

        if len(game.table) == 0:
            # First attack: pick lowest non-trump, or lowest trump
            non_trumps = [c for c in hand if c.suit != game.trump_suit]
            if non_trumps:
                card = min(non_trumps, key=lambda c: c.value)
            else:
                card = min(hand, key=lambda c: c.value)
            return ('attack', card)

        # Subsequent attack
        valid_cards = [c for c in hand if game.can_attack(self.bot_id, c)]
        if not valid_cards:
            return ('pass', None)

        if game.defender_taking:
            # Defender is taking: toss in low non-trumps with matching ranks (ranks <= 10)
            low_toss = [c for c in valid_cards if c.suit != game.trump_suit and c.value <= 10]
            if low_toss:
                card = min(low_toss, key=lambda c: c.value)
                return ('attack', card)
            return ('pass', None)

        # All currently defended: choose whether to add another card
        # Prefer adding lowest non-trump card
        non_trumps = [c for c in valid_cards if c.suit != game.trump_suit]
        if non_trumps:
            # Don't throw away Aces or Kings easily unless late in game
            if len(game.deck) > 6:
                low_cards = [c for c in non_trumps if c.value <= 12]
                if low_cards:
                    card = min(low_cards, key=lambda c: c.value)
                    return ('attack', card)
            else:
                card = min(non_trumps, key=lambda c: c.value)
                return ('attack', card)

        # If only trumps match, only play trump if late game (deck empty)
        if len(game.deck) == 0 and len(hand) <= 3:
            trumps = [c for c in valid_cards if c.suit == game.trump_suit]
            if trumps:
                card = min(trumps, key=lambda c: c.value)
                return ('attack', card)

        # Otherwise pass and let defender win the bout
        return ('pass', None)

    def _decide_defense(self, game):
        undefended = game.undefended_pairs()
        if not undefended:
            return ('wait', None)

        # Find defense for the first undefended attack
        pair_idx, atk_card = undefended[0]
        hand = list(game.hands[self.bot_id])

        valid_defenses = [c for c in hand if game.can_defend(self.bot_id, c, atk_card)]
        if not valid_defenses:
            # Cannot defend: take
            return ('take', None)

        # Separate non-trumps and trumps
        non_trumps = [c for c in valid_defenses if c.suit != game.trump_suit]
        trumps = [c for c in valid_defenses if c.suit == game.trump_suit]

        if non_trumps:
            # Use lowest non-trump
            card = min(non_trumps, key=lambda c: c.value)
            return ('defend', card, pair_idx)

        # Only trumps can beat it
        # If attack card is not trump:
        if atk_card.suit != game.trump_suit:
            # If trump is Ace and early game with deck > 12 cards, consider taking if it's high
            if len(game.deck) > 12 and min(c.value for c in trumps) >= 13:
                return ('take', None)
            card = min(trumps, key=lambda c: c.value)
            return ('defend', card, pair_idx)
        else:
            # Attack card is trump: beat with lowest higher trump
            card = min(trumps, key=lambda c: c.value)
            return ('defend', card, pair_idx)


def selftest():
    """Unit tests for the Durak engine and AI."""
    print("Running Durak engine selftest...")

    # 1. Deck generation
    deck = make_deck()
    assert len(deck) == 36, "Deck must have 36 cards, got %d" % len(deck)
    assert len(set((c.rank, c.suit) for c in deck)) == 36, "Cards must be unique"

    # 2. Card beats logic
    c6s = Card('6', 'S')
    c7s = Card('7', 'S')
    c6h = Card('6', 'H')
    cAh = Card('A', 'H')
    assert c7s.beats(c6s, 'C'), "7S beats 6S"
    assert not c6s.beats(c7s, 'C'), "6S does not beat 7S"
    assert not c6h.beats(c6s, 'C'), "6H does not beat 6S (diff suit, neither trump)"
    assert c6h.beats(c7s, 'H'), "6H (trump) beats 7S (non-trump)"
    assert not c7s.beats(c6h, 'H'), "7S does not beat 6H (trump)"
    assert cAh.beats(c6h, 'H'), "AH (trump) beats 6H (trump)"

    # 3. Game initialization
    game = DurakGame(seed=42)
    assert len(game.hands[DurakGame.PLAYER]) == 6
    assert len(game.hands[DurakGame.BOT]) == 6
    assert len(game.deck) == 24
    assert game.trump_card is not None
    assert game.trump_suit in SUITS

    # 4. Simulation of full autonomous games with DurakAI vs DurakAI
    print("Simulating 20 complete AI vs AI games...")
    ai_bot0 = DurakAI(bot_id=DurakGame.PLAYER)
    ai_bot1 = DurakAI(bot_id=DurakGame.BOT)

    p0_wins = 0
    p1_wins = 0
    draws = 0

    for match in range(20):
        g = DurakGame(seed=100 + match)
        moves = 0
        max_moves = 500

        while not g.game_over and moves < max_moves:
            moves += 1
            act_p = g.active_player()
            active_ai = ai_bot0 if act_p == DurakGame.PLAYER else ai_bot1
            action_tuple = active_ai.decide_move(g)
            action = action_tuple[0]

            if action == 'attack':
                card = action_tuple[1]
                assert g.attack(act_p, card), "Attack failed: %s by %s" % (card, act_p)
            elif action == 'defend':
                card = action_tuple[1]
                pair_idx = action_tuple[2]
                assert g.defend(act_p, card, pair_idx), "Defend failed: %s by %s" % (card, act_p)
            elif action == 'take':
                assert g.take(act_p), "Take failed by %s" % (act_p,)
            elif action == 'pass':
                assert g.pass_turn(act_p), "Pass failed by %s" % (act_p,)
            else:
                assert False, "Unexpected action: %r by %s" % (action_tuple, act_p)

        assert g.game_over, "Game %d should conclude within %d moves, got %d" % (match, max_moves, moves)
        if g.winner == DurakGame.PLAYER:
            p0_wins += 1
        elif g.winner == DurakGame.BOT:
            p1_wins += 1
        else:
            draws += 1

    print("Simulated 20 games: P0 wins=%d, P1 wins=%d, Draws=%d" % (p0_wins, p1_wins, draws))
    print("Durak engine selftest PASSED!")


if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == 'selftest':
        selftest()
    else:
        selftest()
