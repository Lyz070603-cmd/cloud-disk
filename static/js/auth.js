function queryParams() {
  var username = localStorage.getItem("username");
  var token = localStorage.getItem("token");
  return 'username=' + encodeURIComponent(username) + '&token=' + encodeURIComponent(token);
}