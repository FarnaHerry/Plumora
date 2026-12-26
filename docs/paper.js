const paper = document.querySelector('#demo');
const files = document.querySelector('#files');
const note = document.querySelector('#note');
const theme = document.querySelector('#theme');
const count = document.querySelector('#count');
const pages = [note.value, '周末的行囊\n\n- 相机和一卷黑白胶片\n- 保温杯\n- 铅笔两支\n- 一本读到一半的书'];
let current = 0;

function updateCount() {
  count.textContent = Array.from(note.value).length + ' 字符';
}

function select(index) {
  files.children[current].setAttribute('aria-pressed', 'false');
  current = index;
  const tab = files.children[current];
  tab.setAttribute('aria-pressed', 'true');
  tab.scrollIntoView({ block: 'nearest', inline: 'nearest' });
  note.value = pages[index];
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
  const tab = document.createElement('button');
  tab.textContent = '未命名 ' + (pages.length - 1) + '.txt';
  files.append(tab);
  pages.push('');
  select(pages.length - 1);
});

theme.addEventListener('click', () => {
  theme.setAttribute('aria-pressed', String(paper.classList.toggle('dark')));
});

document.querySelector('#save').addEventListener('click', () => {
  const link = document.createElement('a');
  link.download = files.children[current].textContent;
  link.href = URL.createObjectURL(new Blob([note.value], { type: 'text/plain;charset=utf-8' }));
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 10000);
});
updateCount();
