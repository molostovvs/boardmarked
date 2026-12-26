# The numbers of the scene `next-word`

`draw_tables.py` computes the four pictures of `scenes/next-word/` from fixed seeds. No language model is trained or run: the
numbers are emulated, and follow what the publications below describe. It needs Python with NumPy and Pillow, and a font:

```
python3 tools/scene-data/next-word/draw_tables.py GoudyBookletter1911.otf scenes/next-word
```

The font is Goudy Bookletter 1911 by Barry Schwartz, which is in the public domain:
<https://github.com/theleagueof/goudy-bookletter-1911>, commit `85ff5b8`.

| File | Holds |
|---|---|
| `poem.py` | the poem, written for this scene, and the shares of the possible next tokens, written by hand |
| `futures.py` | 600 continuations for each token of the poem, drawn from these shares, and where their threads run |
| `attention.py` | five kinds of attention heads, with 36 threads for the weights of each |

`futures.png` has 14 rows for each token: tone and presence of the threads, 12 columns of heights before and after the choice in
16 bits each, and the numbers of the labels. `labels.png` has three pixels for each label. `words.png` holds the distance to
the edge of the letters, one word in each channel. `attention.png` holds distance back, head and spread of each thread.

## What follows which source

- One token after the other, drawn from shares that add up to one, and each choice is the context of the next:
  Jurafsky and Martin, *Speech and Language Processing*, "Large Language Models", <https://web.stanford.edu/~jurafsky/slp3/7.pdf>.
- Flat shares for nouns and verbs, peaked ones where little can follow: Holtzman et al. 2020, figure 5, <https://arxiv.org/abs/1904.09751>.
- A repeated pattern makes the model surer: figure 4 of the same article.
- `previous_token` and `induction`: Elhage et al. 2021, <https://transformer-circuits.pub/2021/framework/>, and Olsson et al. 2022,
  <https://transformer-circuits.pub/2022/in-context-learning-and-induction-heads/>.
- `punctuation` in later layers, `previous_token` in earlier ones: Clark et al. 2019, <https://aclanthology.org/W19-4828/>. They looked
  at BERT, which also sees later tokens; here all attention goes back.
- `far_nouns` last, because the distance of attention is greatest in the deepest layers: Vig and Belinkov 2019,
  <https://aclanthology.org/W19-4808/>.

The heads are kinds and not a whole model: a real one has hundreds of heads, a vocabulary of many thousand tokens, and often
splits rare words into several tokens. Attention of a token to itself is left out.
