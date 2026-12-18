'use strict';

const photos = [...document.querySelectorAll('.photos a')];
const hero = document.querySelector('.shot');
const viewer = document.querySelector('dialog');
let selected = 0;

function show(index) {
  selected = (index + photos.length) % photos.length;
  const photo = photos[selected];
  hero.href = photo.href;
  for (const img of [hero.querySelector('img'), viewer.querySelector('img')]) {
    img.src = photo.href;
    img.alt = photo.querySelector('img').alt;
  }
  for (const caption of document.querySelectorAll('figcaption span, .caption span')) {
    caption.textContent = photo.textContent;
  }
}

function openShot(event, index) {
  if (!viewer.showModal || event.ctrlKey || event.metaKey || event.shiftKey) return;
  event.preventDefault();
  show(index);
  viewer.showModal();
}
photos.forEach((photo, i) => photo.addEventListener('click', event => openShot(event, i)));
hero.addEventListener('click', event => openShot(event, selected));
for (const button of document.querySelectorAll('[data-step]')) {
  button.addEventListener('click', () => show(selected + Number(button.dataset.step)));
}
viewer.querySelector('.close').addEventListener('click', () => viewer.close());
viewer.addEventListener('click', event => {
  if (event.target === viewer) viewer.close();
});
for (const group of [viewer, document.querySelector('.frame')]) {
  group.addEventListener('keydown', event => {
    if (event.key === 'ArrowRight') show(selected + 1);
    if (event.key === 'ArrowLeft') show(selected - 1);
  });
}

// With scripts disabled each choice is an ordinary link to its guide or PNG.
function choices(group, initial, change) {
  const links = [...group.querySelectorAll('a')];
  function pick(link) {
    for (const option of links) option.setAttribute('aria-pressed', String(option === link));
    change(link);
  }
  for (const link of links) {
    link.addEventListener('click', event => {
      event.preventDefault();
      pick(link);
    });
    link.addEventListener('keydown', event => {
      if (event.key === ' ') {
        event.preventDefault();
        pick(link);
      }
    });
  }
  pick(links.find(link => link.hash === initial) || links[0]);
}

const device = /Android/i.test(navigator.userAgent) ? '#android'
  : /Linux/.test(navigator.platform) ? '#linux' : '#windows';
const platforms = [...document.querySelectorAll('.platform article')];
choices(document.querySelector('#play .switch'), device, link => {
  for (const platform of platforms) platform.hidden = '#' + platform.id !== link.hash;
});
const sample = document.querySelector('.compare > a');
choices(document.querySelector('.compare .switch'), '', link => {
  sample.href = sample.querySelector('img').src = link.href;
  sample.querySelector('img').alt = 'The Nile with the ' + link.textContent + ' filter';
});

// Let linked screenshots and project notes open directly from release pages.
function revealSection() {
  const section = document.getElementById(location.hash.slice(1));
  if (section instanceof HTMLDetailsElement) section.open = true;
}
window.addEventListener('hashchange', revealSection);
revealSection();
