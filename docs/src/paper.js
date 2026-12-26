const root = document.documentElement;
const language = document.querySelector('#language');
const modes = document.querySelectorAll('[data-mode]');
const scheme = matchMedia('(prefers-color-scheme: dark)');
const files = document.querySelector('#files');
const note = document.querySelector('#note');
const count = document.querySelector('#count');
const pages = [];
let current = 0;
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
  const samples = examples[zh ? 'zh' : 'en'];
  Array.from(files.children).forEach((tab, i) => {
    tab.textContent = i === 0 ? translate('山间手记.txt','Hills.txt') : i === 1 ? translate('行囊.md','Packing.md') :
      translate('未命名 ', 'Untitled ') + (i - 1) + '.txt';
  });
  if (pages[current] === undefined) note.value = samples[current];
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

function select(index) {
  files.children[current].setAttribute('aria-pressed', 'false');
  current = index;
  const tab = files.children[current];
  tab.setAttribute('aria-pressed', 'true');
  tab.scrollIntoView({ block: 'nearest', inline: 'nearest' });
  note.value = pages[index] ?? examples[translate('zh', 'en')][index];
  updateCount();
  note.focus({ preventScroll: true });
}

files.addEventListener('click', event => {
  const index = Array.from(files.children).indexOf(event.target);
  if (index !== -1) select(index);
});
note.addEventListener('input', () => {
  pages[current] = note.value;
  updateCount();
});
document.querySelector('#add').addEventListener('click', () => {
  const index = files.children.length;
  const tab = document.createElement('button');
  tab.textContent = translate('未命名 ', 'Untitled ') + (index - 1) + '.txt';
  files.append(tab);
  pages[index] = '';
  select(index);
});
document.querySelector('#save').addEventListener('click', () => {
  const link = document.createElement('a');
  link.download = files.children[current].textContent;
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
