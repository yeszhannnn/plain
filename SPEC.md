# Спецификация языка Plain

Редакция словаря: 2026. Документ описывает поведение двух компиляторов из этого репозитория: `plain` (на Rust, папка `compiler-rs/`) и эталонного `engc.py` (на Python, папка `plainc/`). Они выдают одинаковый LLVM IR и одинаковые сообщения об ошибках, это проверяют тесты. Если документ и компиляторы расходятся, это ошибка, о ней нужно сообщить.

## 1. Исходный файл

- Расширение `.eng`, кодировка UTF-8.
- Регистр букв в словах не важен: `Say`, `say` и `SAY` одинаковы. Текст в кавычках сохраняет регистр.
- Отступы ни на что не влияют, их ставят для удобства чтения.
- Комментарий — строка, которая начинается с `Note:` или `#`.
- Пустые строки ни на что не влияют.

### 1.1 Предложения

Программа состоит из предложений. Предложение заканчивается точкой, концом строки или двоеточием, после которого на той же строке идёт тело (`repeat 5 times: show 'Hello'`).

Длинное предложение можно перенести. Следующая строка продолжает предыдущую, если та кончается запятой или одним из слов `and`, `or`, `with`, `of`, `to`, `by`, `and then`, `followed by`, а также если сама строка начинается с `and then` или `followed by`:

```text
say "This sentence is long" and then name and then ", and it goes on"
  and then "on the next line".
add a new book with title "Dune", author "Frank Herbert",
  year 1965 and rating 4.5 to books.
```

Правило механическое: компилятор смотрит только на последнее слово строки и первые слова следующей.

Точка между двумя цифрами — часть дробного числа (`2.5`). Точки, двоеточия и запятые внутри кавычек относятся к тексту.

### 1.2 Текст в кавычках

Текст берётся в двойные `"…"` или одинарные `'…'` кавычки. Типографские кавычки `“ ” ‘ ’` равнозначны обычным. Апостроф между двумя буквами (`don't`, `user's`) считается частью слова. Пустой текст: `""`.

Внутри кавычек работают `\"` (кавычка), `\\` (обратная косая черта), `\n` (перевод строки) и `\t` (табуляция): `say "She said \"hi\""`.

### 1.3 Нормализация

До разбора компилятор механически упрощает каждое предложение. Шаги идут в таком порядке:

1. Сокращения раскрываются: `that's` → `that is`, `it's` → `it is`, `isn't` → `is not`, `what's` → `what is`, `doesn't` → `does not`.
2. Числа словами превращаются в числа (раздел 3.1).
3. Притяжательная форма `X's Y` становится одним именем (`the user's score`).
4. Удаляются артикли `the`, `a`, `an` и слова вежливости `please`, `just`, `kindly`. Поэтому `a`, `an` и `the` нельзя использовать как имена.
5. Слова-ярлыки `word`, `words`, `text`, `number`, `value`, `phrase` удаляются, если за ними идёт текст в кавычках или число (`say the number 5`), а также если они стоят сразу после глагола печати или ответа перед другим словом (`print the word hello`).
6. Синонимы заменяются ключевыми словами по словарю `lexicon.json`. Побеждает самая длинная подходящая фраза: `is greater than or equal to` распознаётся раньше, чем `is greater than`.
7. `their X` становится переменной пользователя бота (раздел 9.4).

## 2. Типы

| Тип | Как появляется | Как печатается |
|---|---|---|
| целое число | `18`, `five`, арифметика с целыми | `18` |
| дробное число | `2.5`, арифметика с дробными, `square root of` | `2.5`, `4.0` |
| текст | `"hello"`, одно незнакомое слово, `the message` | как есть |
| да/нет | условие (`x is 5`) | `true` / `false` |
| список | `1, 2 and 3`, `an empty list` | `1, 2 and 3`; пустой — `nothing` |
| таблица | `the price of "tea" is 5` | `tea: 5, coffee: 9`; пустая — `nothing` |
| вещь своего вида | `a new book with title "Dune"` (раздел 6.4) | `book (title: Dune, year: 1965)` |
| функция | `a function that turns x into x times 2` (раздел 6.5) | `function` |
| деньги | `19.99 dollars`, `1999 tenge` (раздел 3.4.1) | `19.99 dollars` |

Типы не объявляются. Компилятор выводит их из того, как значения используются во всей программе, включая параметры своих команд и элементы списков.

- Целые числа 64-битные. При переполнении значение переходит через границу, как в машинном коде.
- Дробные числа — 64-битные числа с плавающей точкой, печатаются с 12 значащими цифрами.
- Переменная хранит значения одного типа. Если `age` получила целое число, текстом она уже не станет: это ошибка компиляции.
- Единственное автоматическое преобразование: целое число превращается в дробное там, где ожидается дробное. Если переменной хоть раз присвоено дробное значение, она дробная, и целые значения в ней хранятся как дробные (`set total to 0. add 0.5 to total.` даёт `0.5`).
- В списке все элементы одного типа. `1, 2.5 and 3` — список дробных: `1.0, 2.5 and 3.0`.
- Ключи таблицы — текст или целые числа, значения — любого одного типа, в том числе списки.
- Вещи своего вида передаются по ссылке, как объекты в Java и Python. Пустая ссылка пишется `nothing`.

## 3. Значения

### 3.1 Числа

- Цифрами: `0`, `42`, `-7`, `2.5`, `-0.25`. Минус перед числом записывается символом.
- Словами: `zero` … `nineteen`, `twenty` … `ninety`, `hundred`, `thousand` и их сочетания: `twenty-one`, `one hundred and five`, `two thousand`.
- `once`, `twice`, `thrice` означают `1 times`, `2 times`, `3 times`.
- `one` остаётся словом в `one of …` и после `next`, `this`, `that`, `each`, `any` (`skip to the next one`).

### 3.2 Текст

- В кавычках: `"Hello, world"`.
- Одно слово без кавычек: если переменной с таким именем нет, это текст с исходным написанием (`say Hello` печатает `Hello`). Если переменная есть, берётся её значение.
- Текст из нескольких слов обязательно берётся в кавычки.
- Ключевые слова языка (`done`, `end`, `it`, `times`, `message` и другие из `lexicon.json`) без кавычек текстом не считаются.
- `a new line` (также `line break`, `newline`) — текст из одного перевода строки.

### 3.3 Арифметика

| Операция | Словами | Символом |
|---|---|---|
| сложение | `plus` | `+` |
| вычитание | `minus`, `take away` | `-` |
| умножение | `times`, `multiplied by` | `*`, `×` |
| деление | `divided by` | `/` |
| остаток | `mod`, `modulo`, `the remainder of A divided by B` | `%` |
| степень | `to the power of`, `raised to` | `^` |

- Целое на целое делится нацело с округлением к нулю: `7 / 2` = 3. Если хоть одно число дробное, деление обычное: `7.0 / 2` = 3.5.
- Остаток имеет знак делимого: `-7 mod 2` = -1.
- Целое в отрицательной степени — ошибка выполнения: пишите `2.0 to the power of -1`.
- Деление на ноль останавливает программу с ошибкой.
- Круглые скобки группируют выражения.

Приоритет:
- символы подчиняются школьным правилам: `1 + 2 * 3` = 7;
- словесные операции одной силы читаются слева направо: `10 minus 3 minus 2` = 5; степень читается справа налево;
- словесные операции разной силы без скобок дают ошибку неоднозначности: `1 plus 2 times 3` можно понять двумя способами;
- если в паре операций хотя бы одна записана символом, действуют школьные правила.

### 3.4 Числовые функции

| Запись | Результат |
|---|---|
| `the square root of x` | дробное; от отрицательного — ошибка |
| `the absolute value of x` | того же типа |
| `x squared` | того же типа |
| `x rounded` | целое, половина округляется от нуля: `2.5` → 3 |
| `x rounded up`, `x rounded down` | целое |
| `a random number from 1 to 6` | целое, оба конца включены (также `between 1 and 6`) |
| `one of "a", "b" and "c"` | случайный вариант из перечисленных |
| `one of the guests` | случайный элемент списка |
| `a random decimal from 0 to 1` | дробное, от первого числа включительно до второго |
| `pi` | 3.141592653589793 |
| `the sine of x`, `the cosine of x`, `the tangent of x` | дробное, угол в радианах |
| `the logarithm of x` | натуральный логарифм; от нуля и отрицательных — ошибка |
| `x with 2 decimals` | текст с двумя знаками после точки: `3.14159 with 2 decimals` → `3.14` |

### 3.4.1 Деньги

```text
set price to 1999 tenge.
set coffee to 4.50 dollars.
set discount to (price * 0.15) rounded down.
set total to the sum of prices + 500 tenge - discount.
say (total / 3) rounded.
if 0.1 dollars + 0.2 dollars is 0.3 dollars, say "exact".
```

- Сумма — число с названием валюты: `dollars`, `euros`, `pounds`, `tenge`, `rubles`, `yen`, `yuan`, `rupees` (также в единственном числе и кодом: `usd`, `kzt`…). Деньги хранятся точно, в целых центах (тиынах, копейках); у иены дробной части нет.
- В записанной сумме не может быть больше знаков после точки, чем у валюты: `19.999 dollars` — ошибка компиляции.
- Деньги складываются и вычитаются только с деньгами той же валюты. Деньги умножаются на целые числа. Разные валюты в одном выражении — ошибка компиляции.
- Всё, что может дать часть цента, — умножение на дробное число, деление на число, `the average of` — даёт сумму, которую нужно округлить. Её нельзя сохранить, напечатать, сравнить или передать дальше, пока не написано `rounded` (к ближайшему центу, половина от нуля), `rounded up` или `rounded down`. Без этого программа не компилируется. До округления счёт точный: `(price * 0.15 + fee) rounded` округляется один раз.
- Деньги, делённые на деньги той же валюты, дают дробное число. `x as a decimal` превращает сумму в дробное число.
- Печать: `19.99 dollars`, `1999.00 tenge`, `500 yen`. В JSON сумма записывается числом: `19.99`.
- `the sum of`, `the largest of`, `the smallest of`, сортировка и сравнения работают с деньгами.

### 3.4.2 Exact numbers

```text
if 0.1 exactly + 0.2 exactly is 0.3 exactly, say "exact".
set discount to 1999 * 0.1 exactly.
say discount and then discount rounded.                → 199.9 200
say 1 exactly / 3 and then (1 exactly / 3) with 4 decimals.   → 1/3 0.3333
set rate to "2.5" exactly.
an item has a cost (exact number).
```

- `X exactly` (also `X as an exact number`) makes an exact number from a written number (`0.1 exactly` is exactly one tenth), a whole number or text such as `"2.50"`. A decimal number the program worked out can't become exact: it is already rounded.
- An exact number is a fraction of two 64-bit whole numbers, always in lowest terms. `+ - * /` with exact or whole numbers give an exact number; `to the power of` takes a whole number. Mixing an exact number with a decimal number, and `mod`, are compile errors. A result that does not fit is the runtime error `This exact number is too large.` (kind `math`).
- A whole number becomes an exact number where one is needed: `set total to 0. add 0.25 exactly to total.` makes `total` exact.
- Printing: in full when the number has an end (`0.25`, `199.9`, `3`), otherwise as a fraction (`1/3`). `x with 2 decimals` rounds half away from zero. `rounded`, `rounded up` and `rounded down` give whole numbers, `as a decimal` gives a decimal number, `as a number` cuts towards zero.
- Comparisons, sorting, `the sum of`, `the average of` (exact), `the largest of`, `the smallest of`, `the absolute value of` and `squared` work with exact numbers. In JSON an exact number is written as a number; read from JSON, a number becomes exact as written with up to 12 significant digits.
- The field type is `(exact number)`.

### 3.5 Преобразования

| Запись | Результат |
|---|---|
| `x as a number` | целое; текст должен быть целым числом (`" 42 "` можно), дробное округляется к нулю |
| `x as a decimal` | дробное; из текста вида `3`, `-2.5` |
| `x as text` | текст так, как он был бы напечатан |
| `x is a number` | условие: текст похож на целое или дробное число |

### 3.6 Текст

| Запись | Результат |
|---|---|
| `x in uppercase`, `x in lowercase` | смена регистра для латиницы, кириллицы и казахских букв (Ә Ғ Қ Ң Ө Ұ Ү Һ І) |
| `x trimmed` | без пробелов, табуляций и переводов строк по краям |
| `x with "a" replaced by "b"` | все вхождения заменены |
| `the words of x` | список слов (разделитель — пробелы, табуляции, переводы строк) |
| `the lines of x` | список строк; последний перевод строки не даёт пустой строки |
| `the letters of x` | список букв |
| `x split by ","` | список частей, пустые части сохраняются |
| `list joined with ", "` | текст из элементов списка; `joined together` — без разделителя |
| `the number of letters in x` | длина в буквах (не в байтах) |
| `letter 2 of x`, `the last letter of x` | одна буква |
| `letters 2 to 4 of x` | часть текста; выход за края обрезается |
| `the position of "lo" in x` | где начинается `"lo"`, считая буквы с 1; 0, если не найдено |
| `x padded to 10`, `x padded on the left to 10` | текст, дополненный пробелами справа или слева до 10 букв |
| `x repeated 3 times` | текст три раза подряд |
| `the code of "A"`, `the letter with code 1046` | код буквы (65) и буква по коду (Ж) |

Части текста можно склеивать через `and then` или `followed by` (раздел 5.1), в том числе в значении переменной: `set greeting to "Hi" and then name and then "!"`. `add "!" to greeting` приклеивает текст к переменной без пробела.

### 3.7 `it`

`it` означает последнюю переменную, которой выше по тексту что-то присвоили или которую изменили. Значение `it` определяется при компиляции по порядку предложений.

### 3.8 Как читается «of»

`of` связывает только ближайшее значение, а окончания (`rounded`, `in uppercase`, `joined with`, `as a number` и другие) относятся ко всей фразе перед ними:

```text
say the sum of scores rounded.                 → (the sum of scores) rounded
say the words of poem joined with "-".         → (the words of poem) joined with "-"
say the words of (poem in lowercase).          скобки, чтобы окончание относилось к poem
```

То же правило действует для своих функций: последнее значение после `of` — самое короткое. `the factorial of n minus 1` означает `(the factorial of n) minus 1`; чтобы передать `n minus 1`, нужны скобки.

## 4. Переменные

### 4.1 Имена

Имя — одно слово (`age`, `score`, `r3`) или притяжательная пара (`the user's score`). Переменная появляется в том месте текста, где ей впервые что-то присвоили. Каждая переменная стартует с «нуля» своего типа: `0`, `0.0`, пустой текст, `false`, пустой список, пустая таблица.

До первого присваивания одно слово с таким же написанием считается текстом: `say score.` до `set score to …` печатает `score`.

Имя может состоять из нескольких слов: `set unit price to 4.50 dollars.`, `add 1 to cup count.`, `say total price.` Такое имя появляется при первом присваивании и дальше узнаётся целиком. Первым словом не может быть `item`, `items`, `first`, `last`, `file`, `new`, `every`, `each`, в имени не может быть `of`, `in`, `with` и слов языка.

Command words, the ones that start a sentence (`say`, `show`, `output`, `double`, `halve`, `keep`, `add`, `increase`, `remove`, `sort`, `reverse`, `ask`, `read`, `fetch`, `send`, `wait`, `run`, `reply`, `answer`, `return`, `quit`, `use`, `something`, …), can be names: `set output to 5.` After that the word is read both as the name and as the command, and a sentence that fits both readings is an ambiguity error; `double double.` doubles the name `double`. Other words of the language (`is`, `of`, `to`, `and`, `then`, `joined`, `rounded`, …) can't be names: `"then" is a word the language already uses, so it can't be a name.`

### 4.2 Присваивание

```text
set age to 18.
let age be 18.
age is 18.
the guests are "Ana", "Bob" and "Dana".
set item 2 of the guests to "Zed".
the price of "coffee" is 900.
set ready to age is 18.                  да/нет можно хранить в переменной
```

Форма `X is …` работает, только если имя стоит в начале предложения. После `if`, `until`, `when` слово `is` означает сравнение.

### 4.3 Изменение значений

```text
add 5 to score.            subtract 2 from score.
increase score by 5.       decrease score by 2.
increase score.            decrease score.             на 1
double score.              halve score.                halve у целых делит нацело
add "Eve" to the guests.   добавить в конец списка
add "!" to greeting.       приклеить текст
add 1 to the count of "apples".
```

`add X to Y` выбирает действие по типу `Y`: число — сложение, список — добавление элемента, текст — приклеивание. Если `Y` ещё не существует, то при числовом `X` появляется счётчик с нулём, а при любом другом — новый список.

Запись таблицы, которой ещё нет, при `add`, `increase`, `decrease`, `double` и `halve` начинается с нуля своего типа: `add 1 to the count of word` считает слова без подготовки.

## 5. Команды

### 5.1 Печать

```text
say "Hello".
print the word 'Hello' 5 times.
show "score is" and then score.
say the guests.                          → Ana, Bob and Dana
```

Глаголы: `print`, `show`, `say`, `display`, `output`, `write`, `tell`, `echo`, `announce` и их формы на `-s` и `-ing`.

Части соединяются через `and then` или `followed by` и печатаются в одну строку. Между частями ставится один пробел, кроме трёх случаев: предыдущая часть заканчивается пробелом или переводом строки; следующая часть начинается с пробела или перевода строки; следующая часть начинается со знака `. , ! ? ; : )`.

`N times` в конце предложения повторяет печать N раз. `times` между двумя значениями означает умножение.

### 5.2 Группы

Группа — несколько предложений, которые относятся к одной команде. Группу открывают:
- `do the following N times`, `repeat N times`, `repeat the following N times`;
- `do the following until <условие>`, `keep doing the following while <условие>`;
- `as long as <условие>`, `while <условие>`;
- `for every x in …`, `for every n from A to B`;
- `if <условие>` и `otherwise, if <условие>` без запятой;
- `otherwise` без продолжения;
- `to …` без запятой (своя команда, раздел 6);
- `when someone sends …` без запятой (раздел 9).

Группу закрывают `that's all`, `that's it`, `done` или `end`. Группы своих команд и правил бота закрываются ещё и автоматически, когда начинается следующее определение `to …` или правило `when someone sends …`, а также в конце файла.

Если после заголовка стоит двоеточие и текст на той же строке, тело — это одно предложение.

### 5.3 Повторение и циклы

```text
say hi 3 times.
repeat 3 times: say hi
do the following 3 times. … that's all.

for every guest in the guests, say "Welcome," and then the guest.
for every letter in "кот", say letter.
for every drink in the price, say drink.          ключи таблицы, в порядке добавления
for every n from 1 to 10, say n squared.
for every n from 10 to 1, say n.                  обратный счёт: обе границы записаны числами
for every n from count down to 1, say n.          обратный счёт с вычисляемой границей
for every j from i plus 1 to n, say j.            при i = n не выполнится ни разу

as long as n is more than 1, halve n.
do the following until n is 0. … that's all.
keep doubling n until it is bigger than 100.      одно простое действие
```

- Количество повторений и границы счёта вычисляются один раз перед началом.
- Счёт идёт вниз, только если обе границы записаны числами и первая больше (`from 10 to 1`) или если написано `down to`. В остальных случаях счёт идёт вверх, и цикл пустой, когда начало больше конца. Направление известно при компиляции.
- `for every … in` проходит список так, как он выглядит в момент каждого шага: добавленные во время цикла элементы тоже будут пройдены. Таблица и текст проходятся по снимку, сделанному перед началом.
- `stop the loop` (также `stop repeating`, `leave the loop`) выходит из ближайшего цикла.
- `skip to the next one` (также `skip this one`, `go to the next one`) переходит к следующему шагу.
- Вне цикла эти команды — ошибка компиляции.

### 5.4 Условия

```text
if score is more than 50, say "well done".
if score is more than 50 then say "well done".
otherwise say "try again".

if score is more than 50
  say "well done".
otherwise, if score is more than 20
  say "not bad".
otherwise
  say "try again".
that's all.

say "yay" twice, but only if the user is happy.
```

`otherwise` относится к ближайшему предыдущему `if` без `otherwise` в той же группе, в том числе к последнему звену цепочки `otherwise, if`. Условие в конце предложения (`if`, `when`, `only if`, `but only if`, `provided that`) относится ко всему предложению.

### 5.5 Списки

```text
the guests are "Ana", "Bob" and "Dana".        список из перечисления
set scores to a list of 5.                      список из одного элемента
set crossed to an empty list.
add "Eve" to the guests.
remove "Bob" from the guests.                   первое совпадение; если нет — ничего не происходит
remove item 2 from the guests.
sort the guests.                                по возрастанию; текст — по алфавиту кодов
reverse the guests.
say item 1 of the guests.                       позиции с 1
say the first item of the guests.
say the last item of the guests.
say items 2 to 3 of the guests.                 выход за края обрезается
say the number of items in the guests.
if the guests contain "Ana", say "here".
say the sum of scores.                          также average, largest, smallest
```

- Позиция за пределами списка — ошибка выполнения: `There is no item 5: the list has 3 items.`
- Списки передаются по ссылке: если положить список в другую переменную и изменить его там, изменится и исходный.
- `the average of` всегда дробное. `largest`/`smallest`/`average` пустого списка — ошибка выполнения, `sum` пустого — 0.
- Перечисление через `and` внутри условия читается как логическое «и». Если список нужен в условии или как значение функции, его берут в скобки: `the total of (1, 2 and 3)`.

Сортировка, отбор и преобразование:

```text
sort scores from highest to lowest.             также in descending order; from lowest to highest — по возрастанию
sort the books by year.                         по полю
sort the words by the length of each.           по выражению; each — текущий элемент
set recent to every book in the books where the year of book is more than 1960.
set titles to the title of book for every book in the books.
say n times 2 for every n in scores where n is more than 50.
say the book in the books with the largest year.       также highest, biggest, most, smallest, lowest, least
```

- Сортировка устойчивая: элементы с одинаковым ключом сохраняют порядок.
- `every X in L where …` даёт новый список из подходящих элементов, `E for every X in L` — новый список из значений `E`. `where` можно добавить и ко второй форме.
- `X in L with the largest K` даёт сам элемент, а не ключ. Из нескольких лучших берётся первый. Пустой список — ошибка выполнения.

### 5.5.1 Одновременно

```text
set pages to the page at link for every link in links, at the same time.
set steps to the steps of s for every s in starts, at the same time.
say every s in starts where the steps of s is more than 200, at the same time.
```

- `… for every x in L [where C], at the same time` (также `in parallel`, `all at once`, `simultaneously`) работает так же, как `… for every x in L`, но каждый элемент считается в своём потоке. Результаты идут в порядке элементов.
- Работа одновременно может только вычислять значения. Компилятор проверяет всё, что она вызывает: в ней нельзя печатать, отвечать, спрашивать, писать и удалять файлы, запускать команды, менять общие имена, а также списки, таблицы и вещи, которые существовали до её начала. Собственные имена внутри функций менять можно, читать файлы и делать HTTP-запросы тоже можно. Поэтому результат всегда тот же, что при счёте по одному.
- Если в нескольких элементах случилась ошибка, программа сообщает ошибку элемента с самым маленьким номером. Её можно перехватить через `try`, как любую другую.
- Группу команд (`for every … at the same time, say …`) одновременно выполнить нельзя: сначала посчитайте значения, потом напечатайте их.
- `engc.py run` считает элементы по одному, собранная программа использует потоки. Вывод у них одинаковый.

### 5.5.2 В фоне

```text
set job to the steps of n for every n in numbers, in the background.
say "the program goes on".
say the result of job.
wait for job.
```

- `X, in the background` (также `as background work`) начинает считать `X` в отдельном потоке и сразу даёт значение «фоновая работа». Программа идёт дальше.
- `the result of job` ждёт, пока работа закончится, и даёт её значение; повторный вызов даёт то же значение. `wait for job` только ждёт.
- Всё, что работа берёт снаружи (имена, списки, таблицы, вещи, текст), копируется в момент начала. Если программа потом меняет эти значения, работа этого не видит.
- Как и у работы одновременно (5.5.1), фоновая работа может только вычислять значения: в ней нельзя печатать, менять общие имена и так далее. Кроме того, функции, которые она вызывает, не могут читать общие имена: программа может менять их, пока работа идёт. Всё нужное передаётся в работу явно.
- Ошибка в работе появляется там, где программа ждёт результат, с номером строки, где она случилась, и её можно перехватить через `try`. Если результат так и не понадобился, ошибка ничего не делает.
- Интерпретатор `engc.py run` считает работу сразу, собранная программа — в потоке. Вывод у них одинаковый; различаться может только время, когда работа читает файлы или сеть.
- `the result of x` читается так только если `result` не является своим именем, таблицей или началом своей функции.

### 5.6 Таблицы

```text
the price of "coffee" is 900.                   таблица появляется с первой записью
set the price of "tea" to 600.
say the price of "tea".
if the price of "juice" is unknown, say "no juice".     также is known
remove the price of "tea".
for every drink in the price, say drink and then the price of drink.
say the number of items in the price.
the scores of "Ana" are 95, 88 and 92.          значения могут быть списками
add 1 to the count of "apples".                 отсутствующая запись начинается с нуля
```

Чтение отсутствующей записи без `add`/`increase` — ошибка выполнения: `There is no price of "milk".` Записи хранятся в порядке добавления.

### 5.7 Ввод

```text
ask "What is your name?" and remember the answer as name.
ask "How old are you?" and remember the answer as age.
```

Вопрос печатается с пробелом в конце, ответ читается до конца строки. Тип ответа выводится из того, как переменная используется дальше: если `age` участвует в арифметике, это число, и на ответ, который числом не является, программа печатает `Please type a whole number.` и спрашивает снова. Если подсказок нет, ответ — текст. Конец ввода — ошибка выполнения. В ботах `ask` не работает.

### 5.8 Файлы

```text
read the file "notes.txt" into notes.
for every line in the lines of the file "notes.txt", say line.
write "first line" to the file "out.txt".       перезаписать
add "next line" to the file "out.txt".          дописать в конец
if the file "out.txt" exists, say "found".
delete the file "out.txt".
```

- Пути считаются от папки, из которой запущена программа.
- `write` и `add … to the file` дописывают перевод строки, если текст им не заканчивается. Части соединяются как при печати.
- Нечитаемый файл — ошибка выполнения: `I can't read the file "x".` Удаление несуществующего файла ничего не делает.

### 5.9 Аргументы и выход

- `the arguments` — список текстов, переданных программе: `plain run todo.eng add milk` или `./todo add milk`.
- `stop the program` (также `quit`) завершает программу.

## 6. Свои команды и функции

### 6.1 Команда

```text
to greet someone, say "Hi" and then someone and then "!".
greet "Ana".

to visit a place
  add 1 to visits.
  say "Visiting" and then the place.
that's all.
visit "Almaty".
```

Определение начинается с `to`. Значения, которые команда принимает (параметры), — это слова после `a`, `an` или `some`, а также `someone`, `somebody`, `something`. Остальные слова — неизменная часть фразы. Вызов — та же фраза с конкретными значениями на месте параметров.

### 6.2 Функция

Определение `to find …` (также `to calculate`, `to compute`, `to get`, `to work out`) даёт функцию со значением. Её вызывают как существительное, без слова `find`:

```text
to find the area of a width and a height, give back the width times the height.
say the area of 3 and 4.

to find the factorial of a number
  if the number is at most 1, give back 1.
  give back the number times the factorial of (the number minus 1).
that's all.

to find a number doubled, give back the number times 2.
say 21 doubled.                                 функция, которая начинается с параметра, пишется после значения
```

- `give back X` (также `return X`) сразу возвращает значение.
- `the result is X` задаёт значение, которое вернётся в конце, если раньше не было `give back`.
- Функция, которая ничего не возвращает, — ошибка компиляции.

### 6.3 Правила

- Команды и функции можно вызывать до определения и из самих себя (рекурсия).
- Внутри определения видны его параметры, собственные переменные и общие переменные, заданные выше определения. Новое имя внутри определения — локальная переменная.
- Типы параметров выводятся из тела и из вызовов. Если тело не требует от параметра конкретного типа, функция обобщённая: `to find the first of some things, give back item 1 of the things.` работает и со списком чисел, и со списком книг. Для каждого набора типов компилятор делает отдельную копию функции, как шаблоны в C++.
- Параметр, названный именем вида (`to describe a book`), сразу получает этот вид.
- Первое слово определения должно быть своим словом, а не словом языка: `to show …` нельзя, потому что `show` уже означает печать.
- Если вызов подходит под две фразы сразу, это ошибка неоднозначности.

### 6.3.1 Свои прилагательные

```text
a number is even if it mod 2 is 0.
a word is short if the number of letters in it is less than 4.
an animal is old if the age of the animal is more than 10.

if n is even, say "even".
say every w in words where w is short.
if rex is not old, say "young".
```

`a X is ADJ if <условие>` (также `when`) определяет прилагательное. В условии значение называется словом X или `it`. Дальше `… is ADJ` и `… is not ADJ` работают в любом условии. Прилагательное для вида работает и для его подвидов; разные версии для разных видов выбираются по настоящему виду, как у команд.

### 6.4 Виды (свои типы данных)

```text
a book has a title, an author and a year.
a weather has a temperature (decimal), a windspeed (decimal) and a code (number).
a report has a current weather (a weather) and some notes (a list of texts).

set dune to a new book with title "Dune", author "Frank Herbert" and year 1965.
say the title of dune.                          также dune's title
set the year of dune to 1966.
add 1 to the year of dune.
say dune.                                       → book (title: Dune, author: Frank Herbert, year: 1966)
```

- Описание вида начинается с `a`, `an`, `every` или `each`, затем имя вида и `has`. Поля перечисляются через запятые и `and`; `some` перед именем поля отбрасывается (`some notes` — поле `notes`).
- Типы полей выводятся из использования, как у переменных. В скобках после поля тип можно указать явно: `number`, `decimal`, `text`, `yes/no`, имя вида, `a list of …`, `a table of …`. Поле, названное как вид (`a weather has … and a place`, если есть вид `place`), получает этот вид. Явный тип нужен, когда поле только читается, например из JSON.
- `a new book` создаёт вещь, у которой все поля равны нулю своего типа. После `with` перечисляются начальные значения: `with title "Dune" and year 1965`.
- `the title of dune` и `dune's title` — одно и то же. Если `X of Y` подходит и под поле, и под таблицу, это ошибка неоднозначности.
- `is` для вещей сравнивает, тот же ли это объект. `nothing` — пустая ссылка: `if the next of node is nothing`. Чтение поля у `nothing` — ошибка выполнения `There is no node here: it is nothing.`
- При печати вложенные вещи сокращаются после трёх уровней: `node (value: 1, next: node (...))`.

### 6.4.1 Виды видов

```text
an animal has a name and an age.
a dog is a kind of animal that has a breed.
a cat is a kind of animal.
a cat has a mood.                               поля можно дописать отдельным предложением

to describe an animal, say the name of the animal and then "is an animal.".
to describe a dog, say the name of the dog and then "is a" and then the breed of the dog.

set pets to (a new dog with name "Rex" and breed "beagle") and (a new cat with name "Tom").
for every pet in pets, describe pet.            → Rex is a beagle / Tom is an animal.
if pet is a cat, say the mood of (pet as a cat).
```

- `a X is a kind of Y` объявляет вид X, у которого есть все поля Y, а потом свои: `… that has A and B` (также `with`, `and has`) или отдельное предложение `a X has …`. Порядок объявлений не важен. `a shape is a kind of thing` объявляет вид без родителя и без полей.
- Вещь вида X можно положить туда, где ждут Y: в переменную, список, поле, значение команды. Если в одно место попадают вещи разных видов, его тип — ближайший общий вид (`dog` и `cat` → `animal`). Если общего вида нет, это ошибка компиляции.
- Поле своего вида нельзя назвать как поле родителя.
- `X is a dog` / `X is not a dog` проверяет, что вещь — собака или вид собаки. `nothing` не является никаким видом.
- `X as a dog` даёт ту же вещь как собаку, чтобы прочитать её поля. Если это не собака, программа останавливается с ошибкой `"pet" is a cat, not a dog.` Для текста `as a dog` по-прежнему читает JSON.
- Печать и JSON показывают настоящий вид вещи: собака в переменной-животном печатается как `dog (…)`.

**Версии для разных видов.** Определения с одинаковыми словами, которые отличаются только видом значения (`to describe an animal`, `to describe a dog`), — версии одной команды или функции. При вызове выполняется версия для самого близкого вида, которым вещь является на самом деле. Так вид без собственных полей работает как интерфейс:

```text
a shape is a kind of thing.
a circle is a kind of shape that has a radius (decimal).
a square is a kind of shape that has a side (decimal).
to find the area of a circle, give back pi times the radius of the circle squared.
to find the area of a square, give back the side of the square squared.
say the area of s for every s in shapes.
```

Если версии для вида нет, это ошибка выполнения `"find the area of a shape" has no version for the kind blob.` Версии функции должны давать значение одного типа.

### 6.5 Функции как значения

Функцию можно создать прямо в выражении, положить в переменную, список, таблицу или поле, передать в другую функцию и вернуть из неё.

```text
set doubler to a function that turns x into x times 2.
set adder to a function that takes x and y and gives back x plus y.
say doubler applied to 21.                       → 42
say adder applied to 2 and 3.                    → 5

to find the filter of some things by a test
  give back every t in the things where the test applied to t.
that's all.
say the filter of scores by a function that turns s into s is at least 50.

to find the multiplier by a factor, give back a function that turns x into x times the factor.
set triple to the multiplier by 3.
```

- `a function that turns X into …` и `a function that takes X and Y and gives back …` создают функцию. Значения, которые она принимает, — отдельные слова через запятые и `and`.
- Тело — это всё до конца предложения или до закрывающей скобки, если функция стоит в скобках. Поэтому функцию, которую сразу вызывают или перечисляют с другими значениями, берут в скобки: `(a function that turns x into x plus 1) applied to 3`.
- `F applied to A`, `F applied to A and B` (также `called with`) вызывает функцию. Последнее значение читается коротко, как после `of`: `f applied to x plus 1` означает `(f applied to x) plus 1`.
- Имена снаружи, которые использует тело, копируются в момент создания функции. Если потом присвоить имени новое значение, функция его не увидит. Списки, таблицы и вещи копируются по ссылке, как везде.
- Тело — одно значение, без команд. Функция ничего не меняет сама, она только вычисляет результат.
- Типы значений и результата выводятся из использования. Одна функция-значение работает с одним набором типов; для разных типов создайте две функции или обобщённую функцию `to find …`.
- `say f` печатает `function`. `is` сравнивает, та же ли это функция. В JSON функция записывается как `null`.
- Вызов функции, которой не присвоено значение (например, пустое поле вещи), — ошибка выполнения `"the check of e" holds no function yet.`

## 7. Модули

```text
use "shapes.eng".
```

Подключает определения и предложения другого файла. Путь считается от папки текущего файла. Каждый файл подключается один раз, циклы подключений безопасны. В сообщениях об ошибках указывается файл, где ошибка.

### 7.1 Пакеты

```text
use "https://example.com/lib/geometry.eng".
```

- Файл можно подключить по адресу `https://…` (для проверки на своей машине также `http://127.0.0.1…` и `http://localhost…`). Адрес должен вести к файлу `.eng`, без `?`, `#`, `..` и пустых частей пути.
- Компилятор никогда не ходит в сеть. `plain get program.eng` (или `engc.py get`) скачивает все файлы, которые программа подключает по адресу, и всё, что подключают они (относительный `use` внутри скачанного файла считается от его адреса), в папку `plain-packages/<хост>/<путь>` рядом с программой и записывает SHA-256 каждого файла в `plain.lock`.
- При сборке каждый скачанный файл сверяется с `plain.lock`. Если файла нет: `The package "…" is not downloaded yet. Run: plain get program.eng`. Если файл изменился: `The package "…" is not the one recorded in plain.lock.` Поэтому программа с `plain.lock` собирается одинаково на любой машине.
- `plain.lock` нужно хранить вместе с программой; `plain-packages/` можно хранить или скачивать заново.

### 7.2 The registry: packages by name and version

```text
use the package "geometry" version "1.2".
use the package "colours".
```

- A registry is a JSON index: `{"packages": {"geometry": {"description": "…", "versions": {"1.2.0": {"url": "https://…/geometry.eng", "sha256": "…"}}}}}`. The default one is `https://raw.githubusercontent.com/yeszhannnn/plain-packages/main/index.json`; `PLAIN_REGISTRY` names another.
- Versions are numbers with dots. `version "1.2"` takes the newest `1.2.x`, `version "1"` the newest `1.x`, and no version the newest of all. `plain get` chooses, checks that the file has the SHA-256 the registry lists, downloads it with what it uses (7.1), and records the choice under `names` in `plain.lock`. Compiling reads only `plain.lock`: `The package "geometry" version "1.2" is not in plain.lock yet. Run: plain get program.eng`. Two different versions of one package in one program are an error.
- `plain search WORD` lists the packages whose name or description has the word, with their newest version.
- Publishing is a change to the index: put the file online (for example in a Git repository, at an address with the version in it) and run `plain publish geometry.eng --name geometry --version 1.2.0 --url https://…/geometry.eng`, which prints the entry with its SHA-256 to add to the index.

## 8. Сравнения

| Смысл | Формы |
|---|---|
| равно | `is`, `equals`, `is equal to`, `=` |
| не равно | `is not`, `isn't`, `does not equal`, `is different from`, `!=` |
| больше | `is more than`, `is greater than`, `is bigger than`, `is larger than`, `is higher than`, `is above`, `is over`, `exceeds`, `>` |
| меньше | `is less than`, `is smaller than`, `is fewer than`, `is lower than`, `is below`, `is under`, `<` |
| не меньше | `is at least`, `is not less than`, `>=` |
| не больше | `is at most`, `is not more than`, `<=` |
| содержит | `contains`, `contain`, `includes` (текст, список, таблица по ключу) |
| начинается с | `starts with`, `begins with` |

- Целые и дробные можно сравнивать между собой. Тексты сравниваются по кодам букв.
- `is` для текста точен и учитывает регистр. `contains` и `starts with` для текста регистр не учитывают.
- Условия объединяются через `and`, `or`, `not`. `and` сильнее `or`. Части условия вычисляются слева направо и только пока результат не ясен: в `if the price of x is known and the price of x is more than 5` вторая часть не вычисляется, если записи нет.
- Переменная да/нет — условие сама по себе: `if ready, …`.

## 9. Telegram-боты

Программа становится ботом, если в ней есть хотя бы одно правило `when someone sends …`.

### 9.1 Порядок выполнения

1. Предложения вне правил выполняются один раз при запуске, сверху вниз.
2. Если есть `remember everything in "file.json"`, память загружается из файла.
3. Бот получает сообщения через long polling.
4. Для каждого текстового сообщения правила проверяются сверху вниз; выполняется первое подходящее.
5. После каждого сообщения память сохраняется в файл, если сохранение включено.

Сообщения без текста (фото, стикеры, голосовые) пропускаются.

### 9.2 Правила

| Запись | Срабатывает, когда сообщение… |
|---|---|
| `when someone sends "/start"` | совпадает с текстом без учёта регистра и пробелов по краям |
| `when someone sends "hi", "hello" or "hey"` | совпадает с любым из вариантов |
| `when someone sends a number` | целиком является целым числом |
| `when someone sends a message that contains "price"` | содержит текст без учёта регистра |
| `when someone sends a message that starts with "/buy"` | начинается с текста |
| `when someone sends anything` | любое (также `anything else`, `something`, `a message`) |

Начало правила может звучать и как `when somebody sends`, `when anyone sends`, `when someone writes`, `when someone types`, `when someone says`, `when someone presses`, `when user sends`, `when they send`.

### 9.3 Сообщение и отправитель

| Выражение | Тип | Значение |
|---|---|---|
| `the message`, `their message`, `what they sent` | текст | текст сообщения |
| `their name`, `their first name` | текст | имя отправителя из профиля Telegram |
| `the number they sent` | целое | сообщение как число, или 0 |

### 9.4 Память

- Переменные с `their` (`their score`, `their tasks`) хранятся отдельно для каждого чата. Они существуют с начала программы и у нового пользователя равны нулю своего типа.
- Переменные без `their` общие для всех пользователей.
- `remember everything in "bot-memory.json".` сохраняет общие переменные и все `their …` в JSON-файл после каждого сообщения и загружает их при запуске. Без этой строки память живёт, пока работает процесс. Формат файла одинаков у `engc.py run` и у собранного бинарника.

### 9.5 Ответ

```text
reply "Thanks!".
reply "Hi" and then their name and then "!".
reply "Pick one" with buttons "Yes", "No" and "Maybe".
```

Глаголы: `reply`, `answer`, `respond`, `reply with`, `answer with`, `respond with`, `send back`. Кнопки показываются клавиатурой под полем ввода, по три в ряд; нажатие приходит как обычное сообщение с текстом кнопки.

`reply`, `the message`, `their name`, `the number they sent` и переменные `their …` разрешены только внутри правил и внутри своих команд, которые вызываются из правил. Компилятор проверяет это по всем цепочкам вызовов.

### 9.6 Переменные окружения

| Переменная | Назначение |
|---|---|
| `TELEGRAM_BOT_TOKEN` | токен бота от @BotFather, обязательна |
| `TELEGRAM_API_URL` | адрес Bot API, по умолчанию `https://api.telegram.org` |
| `PLAIN_BOT_EXIT_WHEN_IDLE` | бот завершается, когда новых сообщений нет; для тестов |

## 9.7 Сайты

Программа становится сайтом, если в ней есть правила `when someone opens "/путь"` (GET) или `when someone posts to "/путь"` (POST). Пример целиком — `examples/web/notes.eng`.

```text
when someone opens "/"
  reply the file "page.html" filled with values.
that's all.

when someone posts to "/add"
  run the query "insert into notes (text) values (?)" on "notes.db" with the form field "text".
  add 1 to their added.
  go to "/".
that's all.

when someone opens "/notes/{id}"
  reply "Note number" and then the form field "id".
that's all.
```

- Правила проверяются сверху вниз, срабатывает первое, у которого совпали метод и путь. Часть пути в фигурных скобках (`{id}`) совпадает с любым словом и доступна как поле формы. Если ни одно правило не подошло, ответ — 404 `Not found`.
- `reply …` добавляет текст в ответ; несколько `reply` идут через перевод строки. Тип ответа выбирается по первому знаку: `<` — HTML, `{` или `[` — JSON, иначе обычный текст.
- `go to "/путь"` (также `redirect to`) отвечает перенаправлением 303.
- `the form field "name"` — значение из строки запроса, из отправленной формы или из части пути; пустой текст, если такого нет. `the request path` — путь запроса.
- `their …` — память для каждого посетителя: при первом заходе он получает cookie `plain_id`. `remember everything in "site.json"` сохраняет память на диск, как у ботов.
- Ошибка выполнения в правиле не останавливает сайт: посетитель получает 500 `Something went wrong: …`, сообщение с номером строки пишется в stderr.
- `x as html` (также `escaped for html`) заменяет `& < > " '` на HTML-сущности. `text filled with values` подставляет вместо `{{name}}` значение `name` из таблицы, уже экранированное для HTML; неизвестные имена остаются как есть.
- Many requests are received and answered at the same time, each in its own thread, so a slow or stalled visitor holds up no one (a visitor gets 15 seconds to send a request). The rules run one after another on requests that have fully arrived, so a rule never sees another rule's half-done changes. Slow work inside a rule can use `at the same time` (5.5.1) and `in the background` (5.5.2).
- Порт берётся из переменной окружения `PORT`, по умолчанию 8080. Нельзя совмещать в одной программе правила сайта и бота.

### 9.7.2 Pages built from sentences

```text
reply a page titled "To do" with a heading saying "To do"
  and then a list showing texts
  and then (a form sending to "/add" with a text field named "task" and then a button saying "Add")
  and then a link saying "Clear the list" to "/clear".
```

| Sentence | HTML |
|---|---|
| `a page titled T with …` | a whole page: `<title>`, a style that reads well on phones and desktops (light and dark), the viewport for phones and a link to the app manifest |
| `a heading saying T` | `<h1>T</h1>` |
| `a paragraph saying T` | `<p>T</p>` |
| `a list showing L` | `<ul>` with one `<li>` per item, printed as `say` prints it |
| `a link saying T to U` | `<a href="U">T</a>` |
| `a form sending to U with …` (also `posting to`) | `<form method="post" action="U">…</form>` |
| `a text field named N`, `a password field named N` | a labelled input; its value arrives as `the form field "N"` |
| `a button saying T` | a button that sends the form |

- Every text and address put into these parts is escaped for HTML, so a visitor's text can't change the page. The parts are text and are glued with `and then`.
- What comes after `with` runs to the end of the sentence or the closing bracket, like the body of a function value: put a form in brackets when something follows it.
- A site serves `/manifest.webmanifest` and `/icon.svg` itself (unless a rule answers them), so on a phone "Add to Home Screen" opens it like an app, named after the program's file. Native mobile apps are not made.
- `examples/web/todo.eng` is a to-do app built this way.

### 9.7.1 Accounts and passwords

```text
run the query "insert into people (name, hash) values (?, ?)" on db with name and password hashed as a password.
if the form field "password" matches the password hash stored hash, set their user to name.
```

- `x hashed as a password` gives text like `pbkdf2-sha256$600000$<salt>$<key>`: PBKDF2-HMAC-SHA256 with 600,000 rounds and a random 16-byte salt from the system's secure source. Keep only this text, never the password.
- `p matches the password hash h` (also `matches the hash`) is a yes/no condition. The comparison takes the same time whatever the difference is. Text that is not such a hash matches nothing. A hash made by a native program is checked by the interpreter and the other way round.
- Visitor ids in the `plain_id` cookie come from the system's secure random source (62 bits), and the cookie is `HttpOnly` and `SameSite=Lax`. A signed-in visitor is simply `their user` (any name of your own) set after the password matched; `examples/web/accounts.eng` shows sign up, sign in and sign out.

### 9.8 База данных

```text
run the query "create table if not exists notes (id integer primary key, text text)" on "notes.db".
run the query "insert into notes (text) values (?)" on "notes.db" with the form field "text".
run the query "select id, text from notes where id = ?" on "notes.db" with id and remember the rows as rows.
set found to rows as a list of notes.
```

- Работает с SQLite; файл базы создаётся при первом запросе.
- Значения подставляются только вместо `?` через `with a, b and c`, никогда склейкой текста, поэтому SQL-инъекция невозможна. Значения могут быть числами, текстом, да/нет и деньгами (деньги записываются как дробное число).
- Ответ — текст JSON: список строк, каждая строка — объект `{"столбец": значение}`. Его читают прямо в свои виды: `rows as a list of notes`.
- Ошибка базы — ошибка выполнения вида `database`: `The database said: no such table: x.`

### 9.9 Функции из C и Python

```text
set cube root to the C function "cbrt" from "m" taking a decimal and giving back a decimal.
say cube root applied to 27.0.
set median to the Python function "statistics.median" taking a list of decimals and giving back a decimal.
say median applied to (3.0, 1.0 and 7.0).
```

- `the C function "имя" [from "библиотека"] taking ТИПЫ and giving back ТИП` даёт значение-функцию (6.5), её вызывают через `applied to`. Библиотека пишется без `lib` и расширения: `"m"` линкуется как `-lm`; без `from` функция берётся из стандартной библиотеки C.
- Функция C принимает и возвращает только числа (`long long`), дроби (`double`), текст (`const char *`) и да/нет (`int`). Возвращённый текст копируется; `NULL` становится пустым текстом.
- `the Python function "модуль.имя" taking ТИПЫ and giving back ТИП` вызывает функцию Python в отдельном процессе (`python3` или программа из `PLAIN_PYTHON`). Значения передаются как JSON, поэтому годятся любые типы: списки, таблицы, свои виды, деньги. Имя ищется от самого длинного модуля: `os.path.join`, `str.upper`, `len`.
- Ошибка Python — ошибка выполнения вида `python`: `The Python function "math.sqrt" failed: ValueError: math domain error`.
- Ответ проверяется по объявленному типу: `The Python function "math.floor" gave back 2, which is not text.` — тоже ошибка вида `python`. У вида могут не хватать полей (они станут нулевыми), но лишний или чужой тип не проходит.
- Что функция печатает через `print`, уходит в stderr и не мешает ответу.
- Если функции C нет, интерпретатор сообщает об ошибке вида `library` при вызове, а `build` не собирает программу.
- Интерпретатор вызывает C через `ctypes`, бинарник вызывает его напрямую.

## 10. Ошибки

Программа с ошибкой компиляции не запускается. Ошибка выполнения останавливает программу с кодом 1, если её не перехватили. Сообщения пишутся по-английски, с файлом и номером строки, и совпадают у `engc.py run`, у бинарника `engc.py build` и у бинарника `plain`.

### 10.1 Перехват ошибок

```text
try the following.
  read the file "settings.txt" into settings.
if something goes wrong
  say "Could not read settings:" and then the error.
that's all.

try to read the file "x.txt" into notes, and if that fails, set notes to "".
fail with "Age must be positive".
```

- `try the following` открывает группу. Её закрывает `if something goes wrong` (также `if anything goes wrong`, `if it fails`, `on error`), за которым идут действия при ошибке и `that's all`.
- `try to <действие>` перехватывает ошибку одного действия; `, and if that fails, <действие>` добавляет обработчик в том же предложении. Без обработчика ошибка просто пропускается.
- `the error` (также `what went wrong`) — текст последней перехваченной ошибки.
- `fail with "…"` останавливает программу своей ошибкой. Внутри `try` её можно перехватить, как любую другую. `fail with "Card declined" as "payment"` задаёт ей вид.
- `the error kind` (также `the kind of error`) — вид последней перехваченной ошибки: `math` (деление на ноль, корень и логарифм), `list`, `table`, `text`, `number` (текст не число), `file`, `network`, `json`, `input`, `nothing`, `kind` (`as a dog` не подошло), `function`, `money`, вид, заданный в `fail with … as …`, или `failure` для остальных.
- Перехватываются все ошибки выполнения: выход за список, нет файла, деление на ноль, ошибки сети и JSON, `fail with`.
- `stop the loop` и `give back` внутри `try` работают как обычно.

### 10.2 Сообщения

| Ситуация | Пример сообщения |
|---|---|
| неизвестное слово | `I don't know the word "prnit". Did you mean "print"?` |
| два прочтения | `This sentence can mean 2 different things: …` |
| конфликт типов | `"age" holds a whole number, so it can't become text.` |
| выход за список | `There is no item 5: the list has 3 items.` |
| нет записи | `There is no price of "milk".` |
| деление на ноль | `Division by zero.` |
| не число | `"abc" is not a whole number.` |
| нет файла | `I can't read the file "notes.txt".` |

Компилятор никогда не выбирает одно из нескольких прочтений сам.

## 11. Стандартная библиотека

### 11.1 Сеть

```text
fetch "https://api.example.com/items" into page.
send order to "https://example.com/orders" and remember the reply as answer.
send "plain text" to "https://example.com/notes".
```

- `fetch URL into name` делает GET-запрос и кладёт тело ответа в текст. Ответ с кодом 400 и выше — ошибка выполнения `The request to URL failed with status 404.`, недоступный адрес — `I couldn't reach URL.`
- `send X to URL` делает POST. Вещь, список или таблица отправляются как JSON (`Content-Type: application/json`); текст отправляется как есть, а если он похож на JSON, то тоже с типом JSON.
- Ошибки сети перехватываются через `try`.

### 11.2 JSON

```text
set data to dune as json.                       → {"title": "Dune", "year": 1965}
set copy to data as a book.
set books to page as a list of books.
set counts to page as a table of numbers.
```

- `X as json` превращает любое значение в текст JSON. Поля вида пишутся с подчёркиванием вместо пробела: поле `first name` становится ключом `first_name`.
- `text as <тип>` читает JSON прямо в тип: `a book`, `a list of books`, `a table of numbers`, `a number`, `a decimal`, `text`, `a list of texts`. При чтении ключ поля подходит и с подчёркиванием, и с пробелом.
- Отсутствующий ключ или значение другого типа дают ноль своего типа, а не ошибку. Текст, который не является JSON, — ошибка выполнения `The text is not valid JSON.`

### 11.3 Время

| Запись | Результат |
|---|---|
| `the current time` | вещь вида `moment` с полями `year`, `month`, `day`, `hour`, `minute`, `second` (целые) и `weekday` (текст, `Monday`) |
| `the current timestamp` | целое, секунды с 1970 года |
| `the current time in milliseconds` | целое |
| `wait 2 seconds`, `wait 300 milliseconds` | пауза; можно дробное число |

### 11.4 Система

| Запись | Результат |
|---|---|
| `the environment variable "HOME"` | текст; пустой, если переменной нет |
| `run "ls -l"` | запускает команду оболочки и ждёт её окончания |
| `run "ls -l" and remember the output as listing` | то же, вывод команды попадает в текст |
| `the exit code` | код завершения последней команды |

## 12. Инструменты

| Команда | Что делает |
|---|---|
| `plain check FILE`, `engc.py check FILE` | проверяет программу, ничего не собирая |
| `… check FILE --json` | то же одной строкой JSON: `{"ok": false, "file": "a.eng", "line": 3, "message": "…", "ambiguous": true}` или `{"ok": true, "file": "a.eng"}`; код выхода 0 или 1 |
| `plain explain FILE`, `engc.py explain FILE` | каждое предложение так, как его прочитал компилятор, с номером строки; скобки показывают, что к чему относится: `say (price times 3) and then ((price times 0.15) rounded).` |
| `plain fmt FILE`, `engc.py fmt FILE` | раскладывает программу одним стандартным способом: два пробела на каждый уровень настоящей структуры программы, продолжение длинного предложения на уровень глубже, комментарий — по предложению после него, без пробелов в конце строк и без нескольких пустых строк подряд. Слова не меняются. Если Core IR после этого изменился бы, файл не трогается. `--check` только сообщает, нужен ли `fmt` (код 1) |
| `plain get FILE`, `engc.py get FILE` | скачивает пакеты, которые программа подключает по адресу, и пишет `plain.lock` (раздел 7.1) |
| `engc.py debug FILE [ARGS…]` | runs the program in the interpreter sentence by sentence: `step`, `next` (over commands and functions), `continue`, `break N`, `delete N`, `show NAME`, `names`, `where` (the commands and functions running), `explain` (how this sentence was read), `quit`. After an uncaught error it stops there so the names can be looked at. Its own messages go to stderr |
| `engc.py mcp` | сервер Model Context Protocol (stdio) для ИИ-агентов: инструменты `plain_check`, `plain_explain`, `plain_run` (с вводом, аргументами и ограничением времени) и `plain_guide` |
| `engc.py lsp` | сервер Language Server Protocol для редакторов: ошибки при наборе, при наведении — как прочитано предложение |
| `editors/vscode` | the VS Code extension: highlighting from a TextMate grammar made from `lexicon.json` by `tools/make_grammar.py` (a test checks it is up to date), and the language server for problems, hover and completion (the program's own names, commands, functions and kinds, then the language's phrases) |

`check --json`, `explain` и `fmt` у обоих компиляторов дают одинаковый результат.

### 12.1 Other platforms

`plain build program.eng --target wasm` (also `engc.py build`) makes `program.wasm`, a WebAssembly program for WASI. Run it with any WASI runtime (`wasmtime program.wasm`) or with Node.js 22: `node tools/run-wasm.mjs program.wasm`. It sees the current folder as its files. It needs `wasi-libc` (Debian/Ubuntu: `apt install wasi-libc`). The tests build examples this way with both compilers and check that they print exactly what the native programs print.

- `try` works (setjmp/longjmp become WebAssembly exceptions). Work `at the same time` and `in the background` is done one item after another, which gives the same results; there is no garbage collector, so memory is given back when the program ends.
- A program that fetches pages, serves a site, answers messages, uses a database, calls Python or C libraries, or runs other programs is refused with the reason.

`plain build program.eng --target windows` makes `program.exe` for 64-bit Windows, cross-compiled with MinGW-w64 (`apt install mingw-w64`). It needs the Boehm GC built for MinGW: set `PLAIN_WINDOWS_GC` to a folder with `include/gc.h` and `lib/libgc.a` (build bdwgc with `./configure --host=x86_64-w64-mingw32 --enable-threads=posix --disable-shared --with-libatomic-ops=none`). The same limits as for WebAssembly apply for now. The tests check that Windows programs build and link; they have not yet been run on Windows itself. Руководство для ИИ-агентов — `AGENTS.md`; все его примеры проверяются тестами.

## 13. Словарь

Все синонимы перечислены в `lexicon.json`, редакция указана в его поле `edition` (сейчас 2026).

Правила редакции:
- внутри редакции ни одна фраза не меняет значения и не исчезает; артикли, слова вежливости, слова-ярлыки, числительные, сокращения, знаки и валюты не меняются вовсе;
- новые фразы внутри редакции добавлять можно, только если ни одна программа, которая компилировалась раньше, не читается иначе (примеры и тесты это охраняют);
- всё остальное — новая редакция со своим снимком.

Снимок редакции лежит в `editions/2026.json`, тест `Editions` сверяет с ним словарь.

## 14. Чего пока нет

- a debugger for native programs (the debugger runs programs in the interpreter, which behaves the same);
- sites, network, databases and Python in WebAssembly and Windows programs (12.1), and a Windows build that has been run on Windows;
- inline-кнопок под сообщением и рассылки всем пользователям бота;
- native mobile apps: a site can be installed on a phone's home screen (9.7.2), but there is no build for the app stores;
- HTTPS прямо в программе: сайт работает по HTTP, HTTPS даёт обратный прокси (nginx, Caddy);
- rules of a site running at the same time as each other: requests are received and answered in parallel, the rules run one after another (section 9.7).
