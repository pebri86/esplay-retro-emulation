(function () {
  function $(id) { return document.getElementById(id); }

  function showMsg(text, isError) {
    var box = $('msgbox');
    if (!box) return;
    box.textContent = text;
    box.className = 'msg' + (isError ? ' error' : '');
    box.hidden = false;
  }

  function formatSize(bytes) {
    if (bytes >= 1073741824) return (bytes / 1073741824).toFixed(1) + ' GB';
    if (bytes >= 1048576) return (bytes / 1048576).toFixed(1) + ' MB';
    if (bytes >= 1024) return Math.round(bytes / 1024) + ' KB';
    return bytes + ' B';
  }

  function currentDir() {
    return location.pathname.replace(/^\/+|\/+$/g, '');
  }

  function encodePath(path) {
    return path.split('/').map(encodeURIComponent).join('/');
  }

  function setBusy(state) {
    ['newfile', 'filepath', 'btn-upload', 'appfile', 'appname', 'btn-install'].forEach(function (id) {
      var el = $(id);
      if (el) el.disabled = state;
    });
  }

  function xhrUpload(url, file, onDone) {
    var xhr = new XMLHttpRequest();
    var progress = $('progress');
    var bar = $('progress-bar');
    if (progress) progress.classList.add('active');
    if (bar) bar.style.width = '0%';
    showMsg('Uploading ' + file.name + '...', false);

    xhr.upload.onprogress = function (e) {
      if (!e.lengthComputable) return;
      var pct = Math.round((e.loaded / e.total) * 100);
      if (bar) bar.style.width = pct + '%';
      showMsg('Uploading ' + file.name + '... ' + pct + '%', false);
    };

    xhr.onload = function () {
      if (progress) progress.classList.remove('active');
      if (xhr.status >= 200 && xhr.status < 300) {
        if (bar) bar.style.width = '100%';
        showMsg('Upload complete.', false);
        onDone();
      } else {
        showMsg(xhr.responseText || ('Upload failed (' + xhr.status + ')'), true);
        setBusy(false);
      }
    };

    xhr.onerror = function () {
      if (progress) progress.classList.remove('active');
      showMsg('Connection error while uploading.', true);
      setBusy(false);
    };

    xhr.open('POST', url, true);
    xhr.send(file);
  }

  window.setpath = function () {
    var input = $('newfile');
    var path = $('filepath');
    var fileName = $('filename');
    if (!input || !path || !input.files || !input.files.length) return;
    var file = input.files[0];
    var dir = currentDir();
    path.value = (dir ? dir + '/' : '') + file.name;
    if (fileName) fileName.textContent = file.name + ' (' + formatSize(file.size) + ')';
    var zone = $('dropzone');
    if (zone) zone.classList.add('has-file');
  };

  window.doUpload = function () {
    var input = $('newfile');
    var pathInput = $('filepath');
    if (!input || !input.files || !input.files.length) {
      showMsg('Choose a file first.', true);
      return;
    }
    var path = (pathInput.value || '').trim().replace(/^\/+/, '');
    if (!path) {
      showMsg('Destination path is required.', true);
      return;
    }
    if (path.charAt(path.length - 1) === '/') {
      showMsg('Enter a file name, not a folder.', true);
      return;
    }
    if (!confirm('Upload "' + input.files[0].name + '" to ' + path + '?')) return;
    setBusy(true);
    xhrUpload('/upload/' + encodePath(path), input.files[0], function () {
      setTimeout(function () { location.reload(); }, 350);
    });
  };

  window.doInstall = function () {
    var input = $('appfile');
    var nameInput = $('appname');
    if (!input || !input.files || !input.files.length) {
      showMsg('Choose an app file first.', true);
      return;
    }
    var name = ((nameInput && nameInput.value) || input.files[0].name).trim();
    if (!name) {
      showMsg('App name is required.', true);
      return;
    }
    if (!confirm('Install "' + name + '" to internal storage?')) return;
    setBusy(true);
    xhrUpload('/install/' + encodeURIComponent(name), input.files[0], function () {
      setTimeout(function () { location.href = '/appfs'; }, 350);
    });
  };

  document.addEventListener('DOMContentLoaded', function () {
    var appInput = $('appfile');
    if (appInput) {
      appInput.addEventListener('change', function () {
        var nameInput = $('appname');
        if (nameInput && !nameInput.value && appInput.files && appInput.files.length) {
          nameInput.value = appInput.files[0].name;
        }
      });
    }

    var zone = $('dropzone');
    var fileInput = $('newfile');
    if (zone && fileInput) {
      ['dragenter', 'dragover'].forEach(function (ev) {
        zone.addEventListener(ev, function (e) {
          e.preventDefault();
          zone.classList.add('drag');
        });
      });
      ['dragleave', 'drop'].forEach(function (ev) {
        zone.addEventListener(ev, function (e) {
          e.preventDefault();
          zone.classList.remove('drag');
        });
      });
      zone.addEventListener('drop', function (e) {
        if (e.dataTransfer && e.dataTransfer.files && e.dataTransfer.files.length) {
          fileInput.files = e.dataTransfer.files;
          window.setpath();
        }
      });
    }
  });
})();
