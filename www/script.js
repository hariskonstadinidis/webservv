// If this runs, the server sent script.js with a JavaScript Content-Type.
document.addEventListener('DOMContentLoaded', function () {
    var el = document.getElementById('js-status');
    if (el) { el.textContent = 'JavaScript loaded'; el.className = 'ok'; }
});
