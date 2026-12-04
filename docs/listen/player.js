const audio = document.querySelector("audio");
const now = document.querySelector("#now");
const detail = document.querySelector("#detail");
const error = document.querySelector("#error");
const tracks = document.querySelectorAll(".track");
const collections = document.querySelectorAll("nav button");
let selected = document.querySelector('.track[aria-current="true"]');

function selectTrack(track) {
  if (selected !== track) {
    selected.removeAttribute("aria-current");
    selected = track;
    selected.setAttribute("aria-current", "true");
    now.textContent = track.querySelector(".title").textContent;
    detail.textContent = track.dataset.detail;
    audio.src = "listen/audio/" + track.dataset.file + ".mp3";
  }
  error.hidden = true;
  audio.play().catch(reason => {
    if (selected !== track || reason.name === "AbortError") return;
    error.textContent = reason.name === "NotAllowedError"
      ? "Press play in the audio controls to start this track."
      : "This recording could not be played. Select it again to retry.";
    error.hidden = false;
  });
}

for (const track of tracks) {
  track.addEventListener("click", () => selectTrack(track));
}

for (const button of collections) {
  button.addEventListener("click", () => {
    for (const collection of collections) {
      const active = collection === button;
      collection.setAttribute("aria-pressed", String(active));
      document.getElementById(collection.getAttribute("aria-controls")).hidden = !active;
    }
  });
}

audio.addEventListener("ended", () => {
  const nextRow = selected.closest("li").nextElementSibling;
  if (nextRow) selectTrack(nextRow.querySelector(".track"));
});
