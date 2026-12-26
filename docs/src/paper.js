const root = document.documentElement;
const language = document.querySelector('#language');
const modes = document.querySelectorAll('[data-mode]');
const scheme = matchMedia('(prefers-color-scheme: dark)');
const files = document.querySelector('#files');
const note = document.querySelector('#note');
const count = document.querySelector('#count');
const pages = Array.from(files.children, (element, sample) => ({element, sample}));
const template = pages[0].element.cloneNode(true);
let current = pages[0];
let nextId = 1;
const examples = {
  zh: ['十二月，山里\n\n昨夜下了一场雪。\n\n清早推开窗，远处只剩几笔淡墨。\n桌上的茶还热着，正好写一封信。', '周末的行囊\n\n- 相机和一卷黑白胶片\n- 保温杯\n- 铅笔两支\n- 一本读到一半的书'],
  en: ['December in the hills\n\nIt snowed last night.\n\nThe hills are ink strokes against the sky.\nMy tea is still warm. Time to write a letter.', 'Weekend packing list\n\n- Camera and a roll of film\n- Thermos\n- Two pencils\n- A half-finished book']
};
const translate = (zh, en) => root.lang === 'en' ? en : zh;

function updateCount() {
  count.textContent = Array.from(note.value).length + translate(' 字符', ' characters');
}

function applyTheme(mode) {
  root.dataset.theme = mode;
  root.classList.toggle('dark', mode === 'dark' || (mode === 'system' && scheme.matches));
  for (const button of modes) button.setAttribute('aria-pressed', String(button.dataset.mode === mode));
}

function applyLanguage(pref) {
  root.dataset.language = language.value = pref;
  const zh = pref === 'zh' || (pref === 'system' && /^zh/i.test(navigator.language));
  root.lang = zh ? 'zh-CN' : 'en';
  document.title = 'Plumora · ' + translate('跨平台纯文本记事本', 'Cross-platform text editor');
  language.options[0].textContent = translate('跟随系统', 'System');
  document.querySelectorAll('[data-zh]').forEach(el => {
    el.title = translate(el.dataset.zh, el.dataset.en);
    el.setAttribute('aria-label', el.title);
  });
  pages.forEach(labelPage);
  if (current.text === undefined) note.value = examples[zh ? 'zh' : 'en'][current.sample];
  updateCount();
}

function remember(key, value) {
  try { localStorage.setItem('plumora-' + key, value); } catch {}
}
for (const button of modes) button.addEventListener('click', () => {
  applyTheme(button.dataset.mode);
  remember('theme', button.dataset.mode);
});
language.addEventListener('change', () => {
  applyLanguage(language.value);
  remember('lang', language.value);
});
scheme.addEventListener('change', () => applyTheme(root.dataset.theme));
window.addEventListener('languagechange', () => applyLanguage(language.value));
applyTheme(root.dataset.theme);
applyLanguage(root.dataset.language);

function labelPage(page) {
  const name = page.sample === 0 ? translate('山间手记.txt', 'Hills.txt') :
    page.sample === 1 ? translate('行囊.md', 'Packing.md') :
    translate('未命名 ', 'Untitled ') + page.id + '.txt';
  page.element.firstElementChild.textContent = name;
  page.element.lastElementChild.setAttribute('aria-label', translate('关闭“' + name + '”', 'Close “' + name + '”'));
}

function select(page) {
  current.element.firstElementChild.setAttribute('aria-pressed', 'false');
  current = page;
  page.element.firstElementChild.setAttribute('aria-pressed', 'true');
  page.element.scrollIntoView({block: 'nearest', inline: 'nearest', container: 'nearest'});
  note.value = page.text ?? examples[translate('zh', 'en')][page.sample];
  updateCount();
  note.focus();
}

function addPage() {
  const page = {element: template.cloneNode(true), id: nextId++, text: ''};
  labelPage(page);
  files.append(page.element);
  pages.push(page);
  select(page);
}

function closePage(page) {
  const name = page.element.firstElementChild.textContent;
  if (page.edited && !window.confirm(translate('放弃“' + name + '”中未保存的更改？',
      'Discard unsaved changes to “' + name + '”?'))) return;
  const index = pages.indexOf(page);
  pages.splice(index, 1);
  page.element.remove();
  if (!pages.length) addPage();
  else if (page === current) select(pages[index] ?? pages.at(-1));
  else note.focus();
}

files.addEventListener('click', event => {
  const button = event.target.closest('button');
  const page = pages.find(item => item.element === button?.parentElement);
  if (!page) return;
  if (button.classList.contains('close')) closePage(page);
  else select(page);
});
note.addEventListener('input', () => {
  current.text = note.value;
  current.edited = true;
  updateCount();
});
document.querySelector('#add').addEventListener('click', addPage);
document.querySelector('#save').addEventListener('click', () => {
  const link = document.createElement('a');
  link.download = current.element.firstElementChild.textContent;
  link.href = URL.createObjectURL(new Blob([note.value], { type: 'text/plain;charset=utf-8' }));
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 10000);
});

document.querySelectorAll('.copy').forEach(button => {
  button.addEventListener('click', async () => {
    const code = button.closest('article').querySelector('code');
    try {
      await navigator.clipboard.writeText(code.textContent);
      button.classList.add('copied');
      setTimeout(() => button.classList.remove('copied'), 1800);
    } catch {
      const range = new Range();
      range.selectNodeContents(code);
      window.getSelection().removeAllRanges();
      window.getSelection().addRange(range);
    }
  });
});
