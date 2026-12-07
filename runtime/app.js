// What a Plain app does in the browser. Every screen works without it; with it, screens are better.
// This file is the only copy: plainc/values.py reads it and tools/make_app_files.py puts it into runtime/web.c,
// both without comment lines and indentation, so the interpreter and native programs send the same page.
// Write it so that taking out comment lines and indentation changes nothing: no comment after code on a line.
(function () {
  // Tables: a click on a column's title sorts by it (again: the other way); a search box when there are more than 5 rows.
  document.querySelectorAll("[data-table]").forEach(function (box) {
    var table = box.querySelector("table"), body = table.tBodies[0], rows = [].slice.call(body.rows);
    var heads = [].slice.call(table.tHead.rows[0].cells), by = -1, dir = 1;
    var value = function (row, i) {
      var cell = row.cells[i];
      return cell.className == "num" ? parseFloat(cell.textContent.replace(/,/g, "")) : cell.textContent.toLowerCase();
    };
    heads.forEach(function (th, i) {
      if (rows.length && rows.every(function (r) { return r.cells[i].className == "num"; })) th.className = "num";
      th.querySelector("button").addEventListener("click", function () {
        dir = by == i ? -dir : 1;
        by = i;
        heads.forEach(function (h) { h.removeAttribute("aria-sort"); });
        th.setAttribute("aria-sort", dir == 1 ? "ascending" : "descending");
        rows.sort(function (a, b) {
          var x = value(a, i), y = value(b, i);
          return (x < y ? -1 : x > y ? 1 : 0) * dir;
        });
        rows.forEach(function (r) { body.appendChild(r); });
      });
    });
    var search = box.querySelector(".search"), none = box.querySelector(".none");
    if (rows.length > 5) {
      search.hidden = false;
      search.addEventListener("keydown", function (e) { if (e.key == "Enter") e.preventDefault(); });
      search.addEventListener("input", function () {
        var words = search.value.toLowerCase().trim(), shown = 0;
        rows.forEach(function (r) {
          r.hidden = words != "" && r.textContent.toLowerCase().indexOf(words) < 0;
          if (!r.hidden) shown++;
        });
        none.hidden = shown > 0;
      });
    }
  });
})();
